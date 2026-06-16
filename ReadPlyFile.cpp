#include "ReadPlyFile.h"

int ReadPlyFile::ObjectVertCount = 0;
vector<vec3> ReadPlyFile::position;
vector<vec4> ReadPlyFile::rotation;
vector<vec3> ReadPlyFile::color;
vector<float> ReadPlyFile::op;
vector<vec3> ReadPlyFile::scale;
vector<array<float, 9>> ReadPlyFile::r9;
vector<array<float, 9>> ReadPlyFile::g9;
vector<array<float, 9>> ReadPlyFile::b9;

shared_ptr<PlyData> ReadPlyFile::colors = nullptr;
shared_ptr<PlyData> ReadPlyFile::scales = nullptr;
shared_ptr<PlyData> ReadPlyFile::rotations = nullptr;
shared_ptr<PlyData> ReadPlyFile::vertices = nullptr;
shared_ptr<PlyData> ReadPlyFile::opacity = nullptr;
shared_ptr<PlyData> ReadPlyFile::normals = nullptr;
shared_ptr<PlyData> ReadPlyFile::sh_rest = nullptr;

void ReadPlyFile::read_ply_file(const string& filepath, const bool preload_into_memory = true)
{
    cout << "........................................................................\n";
    cout << "Now Reading: " << filepath << endl;

    unique_ptr<istream> file_stream;
    vector<uint8_t> byte_buffer;

    try
    {
        if (preload_into_memory)
        {
            byte_buffer = read_file_binary(filepath);
            file_stream.reset(new memory_stream((char*)byte_buffer.data(), byte_buffer.size()));
        }
        else
        {
            file_stream.reset(new ifstream(filepath, ios::binary));
        }

        if (!file_stream || file_stream->fail()) throw runtime_error("file_stream failed to open " + filepath);

        file_stream->seekg(0, ios::end);
        const float size_mb = file_stream->tellg() * float(1e-6);
        file_stream->seekg(0, ios::beg);

        PlyFile file;
        file.parse_header(*file_stream);

        cout << "\t[ply_header] Type: " << (file.is_binary_file() ? "binary" : "ascii") << endl;
        for (const auto& c : file.get_comments()) cout << "\t[ply_header] Comment: " << c << endl;
        for (const auto& c : file.get_info()) cout << "\t[ply_header] Info: " << c << endl;

        for (const auto& e : file.get_elements())
        {
            cout << "\t[ply_header] element: " << e.name << " (" << e.size << ")" << endl;
            for (const auto& p : e.properties)
            {
                cout << "\t[ply_header] \tproperty: " << p.name << " (type=" << PropertyTable[p.propertyType].str << ")";
                if (p.isList) cout << " (list_type=" << PropertyTable[p.listType].str << ")";
                cout << endl;
            }
        }

        try { vertices = file.request_properties_from_element("vertex", { "x", "y", "z" }); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }

        try { normals = file.request_properties_from_element("vertex", { "nx", "ny", "nz" }); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }

        try { colors = file.request_properties_from_element("vertex", { "f_dc_0", "f_dc_1", "f_dc_2" }); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }

        for (int i = 0; i < 24; i++)
        {
            vector<string> rest_names;
            rest_names.reserve(24);
            for (int i = 0; i < 24; ++i) rest_names.push_back("f_rest_" + to_string(i));
            try { sh_rest = file.request_properties_from_element("vertex", rest_names); }
            catch (...) {}
        }

        try { opacity = file.request_properties_from_element("vertex", { "opacity" }); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }

        try { scales = file.request_properties_from_element("vertex", { "scale_0", "scale_1", "scale_2"}); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }

        try { rotations = file.request_properties_from_element("vertex", { "rot_0", "rot_1", "rot_2", "rot_3" }); }
        catch (const exception& e) { cerr << "tinyply exception: " << e.what() << endl; }


        manual_timer read_timer;

        read_timer.start();
        file.read(*file_stream);
        read_timer.stop();

        const float parsing_time = static_cast<float>(read_timer.get()) / 1000.f;
        cout << "\tparsing " << size_mb << "mb in " << parsing_time << " seconds [" << (size_mb / parsing_time) << " MBps]" << endl;
        if (vertices) cout << "\tRead " << vertices->count << " total vertices " << endl;
        if (normals) cout << "\tRead " << normals->count << " total vertex normals " << endl;
        if (colors) cout << "\tRead " << colors->count << " total vertex colors " << endl;
        if (sh_rest) cout << "\tRead " << sh_rest->count << " total vertex sh_rest " << endl;
        if (scales)  cout << "\tRead " << scales->count << " total vertex scales " << endl;
        if (rotations) cout << "\tRead " << rotations->count << " total vertex rotations " << endl;
        if (opacity)  cout << "\tRead " << opacity->count << " total vertex opacity " << endl;

        if (vertices) {
            const size_t numVerticesBytes = vertices->buffer.size_bytes();
            position.resize(vertices->count);
            memcpy(position.data(), vertices->buffer.get(), numVerticesBytes);
            ObjectVertCount = position.size();
        }

        if (colors) {
            const size_t numColorsBytes = colors->buffer.size_bytes();
            color.resize(colors->count);
            memcpy(color.data(), colors->buffer.get(), numColorsBytes);
        }

        if (sh_rest) {
            const size_t numShRestBytes = sh_rest->buffer.size_bytes();
            r9.clear(); g9.clear(); b9.clear();
            r9.resize(vertices->count);
            b9.resize(vertices->count);
            g9.resize(vertices->count);

            const float* rest = reinterpret_cast<const float*>(sh_rest->buffer.get());
            const size_t stride = 24;

            for (int i = 0; i < ObjectVertCount; ++i) {
                const float* rest_i = rest + size_t(i) * stride;

                glm::vec3 dc = (i < (int)color.size()) ? color[i] : glm::vec3(1, 1, 1);

                r9[i][0] = dc.r; g9[i][0] = dc.g; b9[i][0] = dc.b;
                for (int k = 0; k < 8; ++k) r9[i][1 + k] = rest_i[0 + k];
                for (int k = 0; k < 8; ++k) g9[i][1 + k] = rest_i[8 + k];
                for (int k = 0; k < 8; ++k) b9[i][1 + k] = rest_i[16 + k];
            }

        }

        if (scales) {
            const size_t numScalesBytes = scales->buffer.size_bytes();
            scale.resize(scales->count);
            memcpy(scale.data(), scales->buffer.get(), numScalesBytes);
        }

        if (rotations) {
            const size_t numRotationsBytes = rotations->buffer.size_bytes();
            rotation.resize(rotations->count);
            memcpy(rotation.data(), rotations->buffer.get(), numRotationsBytes);
        }

        if (opacity) {
            const size_t numOpacityBytes = opacity->buffer.size_bytes();
            op.resize(opacity->count);
            memcpy(op.data(), opacity->buffer.get(), numOpacityBytes);
        }

        {
            vector<float3> verts_floats;
            vector<double3> verts_doubles;
            if (vertices->t == Type::FLOAT32) { /* as floats ... */ }
            if (vertices->t == Type::FLOAT64) { /* as doubles ... */ }
        }
    }
    catch (const exception& e)
    {
        cerr << "Caught tinyply exception: " << e.what() << endl;
    }
}


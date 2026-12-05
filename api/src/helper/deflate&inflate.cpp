#include <algorithm>
#include <charconv>
#include <helper.hpp>
#include <limits>
#include <zlib.h>

constexpr uint32_t chunk_size = 32 * 1024;

struct Compressor {
    z_stream stream{};
    int32_t  status = deflateInit(&stream, Z_BEST_SPEED);

    ~Compressor() {
        if (status == Z_OK)
            deflateEnd(&stream);
    }
};

struct Inflater {
    z_stream stream{};
    int      status = inflateInit(&stream);

    ~Inflater() {
        if (status == Z_OK)
            inflateEnd(&stream);
    }
};

bool deflate(std::ostream& file, char* data, size_t size) {
    thread_local Compressor compressor;
    z_stream&               stream = compressor.stream;
    if (compressor.status != Z_OK || deflateReset(&stream) != Z_OK)
        return false;
    
    stream.next_in = Z_NULL;
    stream.avail_in = 0;

    Bytef chunk[chunk_size];
    while (true) {
        if (!stream.avail_in && size) {
            const uInt count = std::min<size_t>(size, std::numeric_limits<uInt>::max());
            stream.next_in   = reinterpret_cast<Bytef*>(data);
            stream.avail_in  = count;
            data += count;
            size -= count;
        }
        stream.next_out      = chunk;
        stream.avail_out     = sizeof(chunk);
        const int32_t status = deflate(&stream, size ? Z_NO_FLUSH : Z_FINISH);
        if (status != Z_OK && status != Z_STREAM_END)
            return false;
        file.write(reinterpret_cast<const char*>(chunk), sizeof(chunk) - stream.avail_out);
        if (!file || status == Z_STREAM_END)
            return static_cast<bool>(file);
    }
}

bool inflate(std::istream& file, std::string& output) {
    Inflater inflater;
    if (inflater.status != Z_OK)
        return false;

    z_stream& stream = inflater.stream;
    Bytef     input[chunk_size];
    char      decoded[chunk_size];
    int32_t   status;

    do {
        if (!stream.avail_in) {
            file.read(reinterpret_cast<char*>(input), sizeof(input));
            if (file.bad() || !file.gcount())
                return false;
            stream.next_in  = input;
            stream.avail_in = static_cast<uInt>(file.gcount());
        }
        stream.next_out  = reinterpret_cast<Bytef*>(decoded);
        stream.avail_out = sizeof(decoded);
        status           = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END)
            return false;
        output.append(decoded, sizeof(decoded) - stream.avail_out);
    } while (status != Z_STREAM_END);
    return true;
}
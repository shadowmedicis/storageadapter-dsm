// Archive readers for the vendor-tool installer: ZIP (stored or deflate), gzip, tar, raw DEFLATE and xz
// (through xz-embedded). Only ever fed archives whose SHA-256 was checked first.
#include "app.h"

extern "C" {
#include "xz.h"
}

#include <cstdint>
#include <cstring>

namespace sta {

namespace {

uint32_t le32(const unsigned char* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
uint16_t le16(const unsigned char* p) { return (uint16_t)(p[0] | p[1] << 8); }

// ---- DEFLATE (RFC 1951), table-free canonical Huffman decoding
struct Bits {
    const unsigned char* p;
    size_t n, pos = 0;
    uint32_t bitbuf = 0;
    int bitcnt = 0;
    bool err = false;
    int bit() {
        if (!bitcnt) {
            if (pos >= n) { err = true; return 0; }
            bitbuf = p[pos++];
            bitcnt = 8;
        }
        int b = bitbuf & 1;
        bitbuf >>= 1;
        bitcnt--;
        return b;
    }
    uint32_t bits(int k) { uint32_t v = 0; for (int i = 0; i < k; i++) v |= (uint32_t)bit() << i; return v; }
};

struct Huff {
    uint16_t count[16] = {0};
    uint16_t symbol[320] = {0};
    bool build(const uint8_t* len, int n) {
        for (int i = 0; i < 16; i++) count[i] = 0;
        for (int i = 0; i < n; i++) count[len[i]]++;
        count[0] = 0;
        uint16_t offs[16];
        offs[1] = 0;
        for (int i = 1; i < 15; i++) offs[i + 1] = offs[i] + count[i];
        for (int i = 0; i < n; i++) if (len[i]) symbol[offs[len[i]]++] = (uint16_t)i;
        return true;
    }
    int decode(Bits& b) const {
        int code = 0, first = 0, index = 0;
        for (int len = 1; len < 16; len++) {
            code |= b.bit();
            int c = count[len];
            if (code - c < first) return symbol[index + (code - first)];
            index += c;
            first += c;
            first <<= 1;
            code <<= 1;
            if (b.err) return -1;
        }
        return -1;
    }
};

const uint16_t LBASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
const uint8_t LEXT[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
const uint16_t DBASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
const uint8_t DEXT[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

bool codes(Bits& b, std::string& out, const Huff& lit, const Huff& dist, size_t limit) {
    for (;;) {
        int sym = lit.decode(b);
        if (sym < 0 || b.err) return false;
        if (sym < 256) { out += (char)sym; }
        else if (sym == 256) return true;
        else {
            sym -= 257;
            if (sym >= 29) return false;
            size_t len = LBASE[sym] + b.bits(LEXT[sym]);
            int ds = dist.decode(b);
            if (ds < 0 || ds >= 30) return false;
            size_t d = DBASE[ds] + b.bits(DEXT[ds]);
            if (d > out.size()) return false;
            size_t start = out.size() - d;
            for (size_t i = 0; i < len; i++) out += out[start + i];
        }
        if (out.size() > limit) return false;
    }
}

}  // namespace

bool inflateRaw(const unsigned char* in, size_t inLen, std::string& out, size_t expect) {
    Bits b{in, inLen};
    out.clear();
    out.reserve(expect);
    size_t limit = expect ? expect + 1024 : (size_t)512 * 1024 * 1024;
    int last;
    do {
        last = b.bit();
        int type = (int)b.bits(2);
        if (b.err) return false;
        if (type == 0) {
            b.bitcnt = 0;
            if (b.pos + 4 > inLen) return false;
            uint16_t len = le16(in + b.pos), nlen = le16(in + b.pos + 2);
            b.pos += 4;
            if ((uint16_t)~nlen != len || b.pos + len > inLen) return false;
            out.append((const char*)in + b.pos, len);
            b.pos += len;
        } else if (type == 1) {
            static Huff flit, fdist;
            static bool init = false;
            if (!init) {
                uint8_t l[288];
                for (int i = 0; i < 144; i++) l[i] = 8;
                for (int i = 144; i < 256; i++) l[i] = 9;
                for (int i = 256; i < 280; i++) l[i] = 7;
                for (int i = 280; i < 288; i++) l[i] = 8;
                flit.build(l, 288);
                uint8_t d[30];
                for (int i = 0; i < 30; i++) d[i] = 5;
                fdist.build(d, 30);
                init = true;
            }
            if (!codes(b, out, flit, fdist, limit)) return false;
        } else if (type == 2) {
            int nlen = (int)b.bits(5) + 257, ndist = (int)b.bits(5) + 1, ncode = (int)b.bits(4) + 4;
            static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
            uint8_t lengths[320] = {0};
            for (int i = 0; i < ncode; i++) lengths[order[i]] = (uint8_t)b.bits(3);
            Huff lencode;
            lencode.build(lengths, 19);
            int idx = 0;
            uint8_t all[320] = {0};
            while (idx < nlen + ndist) {
                int sym = lencode.decode(b);
                if (sym < 0 || b.err) return false;
                if (sym < 16) all[idx++] = (uint8_t)sym;
                else {
                    int rep, val = 0;
                    if (sym == 16) { if (!idx) return false; val = all[idx - 1]; rep = 3 + (int)b.bits(2); }
                    else if (sym == 17) rep = 3 + (int)b.bits(3);
                    else rep = 11 + (int)b.bits(7);
                    if (idx + rep > nlen + ndist) return false;
                    while (rep--) all[idx++] = (uint8_t)val;
                }
            }
            Huff lit, dist;
            lit.build(all, nlen);
            dist.build(all + nlen, ndist);
            if (!codes(b, out, lit, dist, limit)) return false;
        } else return false;
    } while (!last);
    return !b.err;
}

bool zipRead(const std::string& zip, const std::string& name, std::string& out, std::string& err) {
    const unsigned char* z = (const unsigned char*)zip.data();
    size_t n = zip.size();
    if (n < 22) { err = "not a zip archive"; return false; }
    size_t eocd = std::string::npos;
    for (size_t i = n - 22 + 1; i-- > 0 && n - i < 66000;)
        if (le32(z + i) == 0x06054b50) { eocd = i; break; }
    if (eocd == std::string::npos) { err = "zip directory not found"; return false; }
    uint16_t entries = le16(z + eocd + 10);
    size_t cd = le32(z + eocd + 16);
    for (uint16_t e = 0; e < entries; e++) {
        if (cd + 46 > n || le32(z + cd) != 0x02014b50) { err = "bad zip directory"; return false; }
        uint16_t method = le16(z + cd + 10), fnl = le16(z + cd + 28), exl = le16(z + cd + 30), cml = le16(z + cd + 32);
        uint32_t csize = le32(z + cd + 20), usize = le32(z + cd + 24), lho = le32(z + cd + 42);
        if (cd + 46 + fnl > n) { err = "bad zip directory"; return false; }
        std::string fn((const char*)z + cd + 46, fnl);
        cd += 46 + fnl + exl + cml;
        if (fn != name) continue;
        if ((size_t)lho + 30 > n || le32(z + lho) != 0x04034b50) { err = "bad zip entry header"; return false; }
        size_t data = lho + 30 + le16(z + lho + 26) + le16(z + lho + 28);
        if (data + csize > n) { err = "truncated zip entry"; return false; }
        if (method == 0) out.assign((const char*)z + data, csize);
        else if (method == 8) { if (!inflateRaw(z + data, csize, out, usize)) { err = "cannot inflate " + name; return false; } }
        else { err = "unsupported zip method " + std::to_string(method); return false; }
        if (out.size() != usize) { err = "size mismatch for " + name; return false; }
        return true;
    }
    err = name + " not found in the archive";
    return false;
}

std::vector<std::string> zipNames(const std::string& zip) {
    std::vector<std::string> names;
    const unsigned char* z = (const unsigned char*)zip.data();
    size_t n = zip.size();
    if (n < 22) return names;
    size_t eocd = std::string::npos;
    for (size_t i = n - 22 + 1; i-- > 0 && n - i < 66000;)
        if (le32(z + i) == 0x06054b50) { eocd = i; break; }
    if (eocd == std::string::npos) return names;
    uint16_t entries = le16(z + eocd + 10);
    size_t cd = le32(z + eocd + 16);
    for (uint16_t e = 0; e < entries; e++) {
        if (cd + 46 > n || le32(z + cd) != 0x02014b50) break;
        uint16_t fnl = le16(z + cd + 28), exl = le16(z + cd + 30), cml = le16(z + cd + 32);
        if (cd + 46 + fnl > n) break;
        names.emplace_back((const char*)z + cd + 46, fnl);
        cd += 46 + fnl + exl + cml;
    }
    return names;
}

bool gunzip(const std::string& in, std::string& out, std::string& err) {
    const unsigned char* d = (const unsigned char*)in.data();
    size_t n = in.size();
    if (n < 18 || d[0] != 0x1f || d[1] != 0x8b || d[2] != 8) { err = "not a gzip stream"; return false; }
    int flg = d[3];
    size_t off = 10;
    if (flg & 4) { if (off + 2 > n) { err = "bad gzip header"; return false; } off += 2 + le16(d + off); }
    if (flg & 8) { while (off < n && d[off]) off++; off++; }
    if (flg & 16) { while (off < n && d[off]) off++; off++; }
    if (flg & 2) off += 2;
    if (off >= n - 8) { err = "bad gzip header"; return false; }
    uint32_t isize = le32(d + n - 4);   // trailer: CRC32, then the size modulo 2^32
    if (!inflateRaw(d + off, n - 8 - off, out, isize)) { err = "cannot inflate the gzip stream"; return false; }
    if ((uint32_t)out.size() != isize) { err = "gzip size mismatch"; return false; }
    return true;
}

bool tarFind(const std::string& tar, const std::string& suffix, std::string& out, std::string* foundName) {
    size_t off = 0;
    std::string longName;
    while (off + 512 <= tar.size()) {
        const char* h = tar.data() + off;
        if (h[0] == 0) return false;   // end of archive
        bool hadLong = !longName.empty();
        std::string name = hadLong ? longName : std::string(h, strnlen(h, 100));
        longName.clear();
        if (!hadLong && memcmp(h + 257, "ustar", 5) == 0 && h[345]) name = std::string(h + 345, strnlen(h + 345, 155)) + "/" + name;
        size_t size = (size_t)strtoull(std::string(h + 124, strnlen(h + 124, 12)).c_str(), nullptr, 8);
        char type = h[156];
        size_t data = off + 512;
        if (data + size > tar.size()) return false;
        if (type == 'L') longName = std::string(tar.data() + data, strnlen(tar.data() + data, size));
        else if ((type == '0' || type == 0) && name.size() >= suffix.size() && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0) {
            out.assign(tar, data, size);
            if (foundName) *foundName = name;
            return true;
        }
        off = data + (size + 511) / 512 * 512;
    }
    return false;
}

bool xzDecode(const std::string& in, std::string& out, std::string& err) {
    xz_crc32_init();
    xz_crc64_init();
    struct xz_dec* s = xz_dec_init(XZ_DYNALLOC, (uint32_t)1 << 27);
    if (!s) { err = "xz: out of memory"; return false; }
    std::string buf(1 << 20, '\0');
    struct xz_buf b;
    b.in = (const uint8_t*)in.data();
    b.in_pos = 0;
    b.in_size = in.size();
    b.out = (uint8_t*)&buf[0];
    b.out_pos = 0;
    b.out_size = buf.size();
    out.clear();
    for (;;) {
        enum xz_ret r = xz_dec_run(s, &b);
        // the RPM's xz stream carries a SHA-256 check that xz-embedded does not verify; the
        // whole archive's SHA-256 was checked before, so decoding goes on
        if (r == XZ_UNSUPPORTED_CHECK) r = XZ_OK;
        if (b.out_pos == b.out_size || r == XZ_STREAM_END) { out.append(buf.data(), b.out_pos); b.out_pos = 0; }
        if (r == XZ_STREAM_END) break;
        if (r != XZ_OK) { err = "xz error " + std::to_string((int)r); xz_dec_end(s); return false; }
        if (out.size() > (size_t)256 * 1024 * 1024) { err = "xz output too large"; xz_dec_end(s); return false; }
        if (b.in_pos == b.in_size && b.out_pos == 0 && r == XZ_OK) {
            // xz_dec_run needs room to flush: loop again; stop if nothing moves
            enum xz_ret r2 = xz_dec_run(s, &b);
            if (r2 == XZ_STREAM_END) { out.append(buf.data(), b.out_pos); break; }
            if (b.out_pos == 0) { err = "xz: truncated input"; xz_dec_end(s); return false; }
            out.append(buf.data(), b.out_pos);
            b.out_pos = 0;
        }
    }
    xz_dec_end(s);
    return true;
}

}  // namespace sta

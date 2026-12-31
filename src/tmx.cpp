#include "tmx.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace {

namespace fs = std::filesystem;

struct XmlNode {
    std::string name;
    std::map<std::string, std::string> attrs;
    std::string text;
    std::vector<XmlNode> children;

    bool has(const char* key) const { return attrs.find(key) != attrs.end(); }
    std::string attrOr(const char* key, const char* def = "") const {
        auto it = attrs.find(key);
        return it == attrs.end() ? std::string(def) : it->second;
    }
    const XmlNode* child(const char* childName) const {
        for (const auto& c : children) {
            if (c.name == childName) return &c;
        }
        return nullptr;
    }
};

bool readTextFile(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream ss;
    ss << f.rdbuf();
    out = ss.str();
    return true;
}

void appendUtf8(std::string& out, unsigned cp) {
    if (cp < 0x80) {
        out.push_back((char)cp);
    } else if (cp < 0x800) {
        out.push_back((char)(0xC0 | (cp >> 6)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back((char)(0xE0 | (cp >> 12)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    } else {
        out.push_back((char)(0xF0 | (cp >> 18)));
        out.push_back((char)(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back((char)(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back((char)(0x80 | (cp & 0x3F)));
    }
}

std::string decodeEntities(const std::string& in) {
    if (in.find('&') == std::string::npos) return in;
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) {
        if (in[i] != '&') {
            out.push_back(in[i]);
            continue;
        }
        size_t semi = in.find(';', i + 1);
        if (semi == std::string::npos || semi - i > 12) {
            out.push_back('&');
            continue;
        }
        std::string ent = in.substr(i + 1, semi - i - 1);
        bool handled = true;
        if (ent == "amp") out.push_back('&');
        else if (ent == "lt") out.push_back('<');
        else if (ent == "gt") out.push_back('>');
        else if (ent == "quot") out.push_back('"');
        else if (ent == "apos") out.push_back('\'');
        else if (!ent.empty() && ent[0] == '#') {
            unsigned long cp = 0;
            if (ent.size() > 2 && (ent[1] == 'x' || ent[1] == 'X'))
                cp = std::strtoul(ent.c_str() + 2, nullptr, 16);
            else
                cp = std::strtoul(ent.c_str() + 1, nullptr, 10);
            appendUtf8(out, (unsigned)cp);
        } else handled = false;
        if (handled) i = semi;
        else out.push_back('&');
    }
    return out;
}

bool startsWith(const std::string& s, size_t pos, const char* prefix) {
    size_t n = std::strlen(prefix);
    return pos + n <= s.size() && s.compare(pos, n, prefix) == 0;
}

void skipMisc(const std::string& s, size_t& pos) {
    while (pos < s.size()) {
        while (pos < s.size() && (unsigned char)s[pos] <= ' ') ++pos;
        if (startsWith(s, pos, "<?")) {
            size_t e = s.find("?>", pos + 2);
            pos = (e == std::string::npos) ? s.size() : e + 2;
        } else if (startsWith(s, pos, "<!--")) {
            size_t e = s.find("-->", pos + 4);
            pos = (e == std::string::npos) ? s.size() : e + 3;
        } else if (startsWith(s, pos, "<!DOCTYPE")) {
            size_t e = s.find('>', pos + 9);
            pos = (e == std::string::npos) ? s.size() : e + 1;
        } else {
            break;
        }
    }
}

bool parseElement(const std::string& s, size_t& pos, XmlNode& out, std::string& err);

bool parseChildren(const std::string& s, size_t& pos, XmlNode& out, std::string& err) {
    while (pos < s.size()) {
        if (s[pos] == '<') {
            if (startsWith(s, pos, "</")) {
                size_t e = s.find('>', pos + 2);
                if (e == std::string::npos) {
                    err = "unterminated closing tag";
                    return false;
                }
                std::string closeName = s.substr(pos + 2, e - pos - 2);
                while (!closeName.empty() && (unsigned char)closeName.back() <= ' ') closeName.pop_back();
                if (closeName != out.name) {
                    err = "mismatched closing tag </" + closeName + "> for <" + out.name + ">";
                    return false;
                }
                pos = e + 1;
                return true;
            }
            if (startsWith(s, pos, "<!--")) {
                size_t e = s.find("-->", pos + 4);
                if (e == std::string::npos) { err = "unterminated comment"; return false; }
                pos = e + 3;
                continue;
            }
            if (startsWith(s, pos, "<![CDATA[")) {
                size_t e = s.find("]]>", pos + 9);
                if (e == std::string::npos) { err = "unterminated CDATA"; return false; }
                out.text.append(s, pos + 9, e - (pos + 9));
                pos = e + 3;
                continue;
            }
            if (startsWith(s, pos, "<?")) {
                size_t e = s.find("?>", pos + 2);
                pos = (e == std::string::npos) ? s.size() : e + 2;
                continue;
            }
            XmlNode child;
            if (!parseElement(s, pos, child, err)) return false;
            out.children.push_back(std::move(child));
        } else {
            size_t e = s.find('<', pos);
            if (e == std::string::npos) e = s.size();
            out.text.append(decodeEntities(s.substr(pos, e - pos)));
            pos = e;
        }
    }
    err = "unclosed element <" + out.name + ">";
    return false;
}

bool parseElement(const std::string& s, size_t& pos, XmlNode& out, std::string& err) {
    if (pos >= s.size() || s[pos] != '<') {
        err = "expected '<'";
        return false;
    }
    ++pos;
    size_t nameStart = pos;
    while (pos < s.size()) {
        char c = s[pos];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '/' || c == '>') break;
        ++pos;
    }
    out.name = s.substr(nameStart, pos - nameStart);
    if (out.name.empty()) {
        err = "empty element name";
        return false;
    }
    // Attributes.
    while (pos < s.size()) {
        while (pos < s.size() && (unsigned char)s[pos] <= ' ') ++pos;
        if (pos >= s.size()) { err = "unexpected end of document"; return false; }
        if (s[pos] == '/' && pos + 1 < s.size() && s[pos + 1] == '>') {
            pos += 2;
            return true;
        }
        if (s[pos] == '>') {
            ++pos;
            break;
        }
        size_t aStart = pos;
        while (pos < s.size() && s[pos] != '=' && s[pos] != '>' && s[pos] != '/' &&
               (unsigned char)s[pos] > ' ')
            ++pos;
        std::string aName = s.substr(aStart, pos - aStart);
        while (pos < s.size() && (unsigned char)s[pos] <= ' ') ++pos;
        if (pos >= s.size() || s[pos] != '=') {
            err = "attribute without '=' in <" + out.name + ">";
            return false;
        }
        ++pos;
        while (pos < s.size() && (unsigned char)s[pos] <= ' ') ++pos;
        if (pos >= s.size() || (s[pos] != '"' && s[pos] != '\'')) {
            err = "unquoted attribute in <" + out.name + ">";
            return false;
        }
        char quote = s[pos++];
        size_t vStart = pos;
        while (pos < s.size() && s[pos] != quote) ++pos;
        if (pos >= s.size()) {
            err = "unterminated attribute value in <" + out.name + ">";
            return false;
        }
        std::string val = decodeEntities(s.substr(vStart, pos - vStart));
        ++pos;
        out.attrs[aName] = val;
    }
    return parseChildren(s, pos, out, err);
}

bool parseDocument(const std::string& s, XmlNode& doc, std::string& err) {
    size_t pos = 0;
    if (s.size() >= 3 && (unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
        (unsigned char)s[2] == 0xBF)
        pos = 3;
    doc.name = "#document";
    while (true) {
        skipMisc(s, pos);
        if (pos >= s.size()) break;
        if (s[pos] != '<') {
            // Stray text at top level: skip it.
            size_t e = s.find('<', pos);
            pos = (e == std::string::npos) ? s.size() : e;
            continue;
        }
        XmlNode child;
        if (!parseElement(s, pos, child, err)) return false;
        doc.children.push_back(std::move(child));
    }
    if (doc.children.empty()) {
        err = "empty XML document";
        return false;
    }
    return true;
}

int toInt(const std::string& s, int def = 0) {
    if (s.empty()) return def;
    char* end = nullptr;
    long v = std::strtol(s.c_str(), &end, 10);
    if (end == s.c_str()) return def;
    return (int)v;
}

float toFloat(const std::string& s, float def = 0.f) {
    if (s.empty()) return def;
    char* end = nullptr;
    double v = std::strtod(s.c_str(), &end);
    if (end == s.c_str()) return def;
    return (float)v;
}

std::string joinPath(const std::string& dir, const std::string& rel) {
    if (rel.empty()) return rel;
    fs::path p(rel);
    if (p.is_absolute() || dir.empty()) return p.lexically_normal().string();
    return (fs::path(dir) / p).lexically_normal().string();
}

bool parseTileset(const XmlNode& node, const std::string& dir, int firstgid, TmxTileset& ts) {
    ts.firstgid = firstgid;
    ts.name = node.attrOr("name");
    ts.tileWidth = toInt(node.attrOr("tilewidth", "32"), 32);
    ts.tileHeight = toInt(node.attrOr("tileheight", "32"), 32);
    ts.tileCount = toInt(node.attrOr("tilecount", "0"), 0);
    ts.columns = toInt(node.attrOr("columns", "0"), 0);
    if (const XmlNode* off = node.child("tileoffset")) {
        ts.offsetX = toInt(off->attrOr("x", "0"));
        ts.offsetY = toInt(off->attrOr("y", "0"));
    }
    if (const XmlNode* img = node.child("image")) {
        ts.imageSource = joinPath(dir, img->attrOr("source"));
        ts.imageWidth = toInt(img->attrOr("width", "0"));
        ts.imageHeight = toInt(img->attrOr("height", "0"));
        if (ts.columns <= 0 && ts.imageWidth > 0 && ts.tileWidth > 0)
            ts.columns = ts.imageWidth / ts.tileWidth;
        if (ts.tileCount <= 0 && ts.imageWidth > 0 && ts.imageHeight > 0 && ts.tileWidth > 0 &&
            ts.tileHeight > 0)
            ts.tileCount = (ts.imageWidth / ts.tileWidth) * (ts.imageHeight / ts.tileHeight);
    }
    for (const auto& c : node.children) {
        if (c.name != "tile") continue;
        int id = toInt(c.attrOr("id", "0"));
        const XmlNode* img = c.child("image");
        if (!img) continue;
        TmxTileImage ti;
        ti.source = joinPath(dir, img->attrOr("source"));
        ti.width = toInt(img->attrOr("width", "0"));
        ti.height = toInt(img->attrOr("height", "0"));
        ts.tileImages[id] = ti;
    }
    return true;
}

}  // namespace

bool loadTmxMap(const std::string& path, TmxMap& out) {
    out = TmxMap{};
    std::error_code ec;
    fs::path abs = fs::absolute(fs::path(path), ec);
    if (ec) abs = fs::path(path);
    abs = abs.lexically_normal();
    const std::string baseDir = abs.parent_path().string();
    out.baseDir = baseDir;

    std::string text;
    if (!readTextFile(abs.string(), text)) {
        std::fprintf(stderr, "[tmx] cannot open map '%s'\n", abs.string().c_str());
        return false;
    }
    XmlNode doc;
    std::string err;
    if (!parseDocument(text, doc, err)) {
        std::fprintf(stderr, "[tmx] XML parse error in '%s': %s\n", abs.string().c_str(), err.c_str());
        return false;
    }
    const XmlNode* mapNode = nullptr;
    for (const auto& c : doc.children) {
        if (c.name == "map") { mapNode = &c; break; }
    }
    if (!mapNode) {
        std::fprintf(stderr, "[tmx] '%s' has no <map> root\n", abs.string().c_str());
        return false;
    }
    out.width = toInt(mapNode->attrOr("width", "0"));
    out.height = toInt(mapNode->attrOr("height", "0"));
    out.tileWidth = toInt(mapNode->attrOr("tilewidth", "32"), 32);
    out.tileHeight = toInt(mapNode->attrOr("tileheight", "32"), 32);
    if (out.width <= 0 || out.height <= 0 || out.tileWidth <= 0 || out.tileHeight <= 0) {
        std::fprintf(stderr, "[tmx] '%s' has invalid map dimensions\n", abs.string().c_str());
        return false;
    }

    for (const auto& c : mapNode->children) {
        if (c.name == "tileset") {
            int firstgid = toInt(c.attrOr("firstgid", "1"), 1);
            TmxTileset ts;
            std::string source = c.attrOr("source");
            if (!source.empty()) {
                fs::path tsxPath = fs::path(joinPath(baseDir, source));
                std::string tsxText;
                if (!readTextFile(tsxPath.string(), tsxText)) {
                    std::fprintf(stderr, "[tmx] cannot open tileset '%s'\n", tsxPath.string().c_str());
                    continue;
                }
                XmlNode tsDoc;
                std::string tsErr;
                if (!parseDocument(tsxText, tsDoc, tsErr)) {
                    std::fprintf(stderr, "[tmx] XML parse error in '%s': %s\n", tsxPath.string().c_str(),
                                 tsErr.c_str());
                    continue;
                }
                const XmlNode* tsNode = nullptr;
                for (const auto& tc : tsDoc.children) {
                    if (tc.name == "tileset") { tsNode = &tc; break; }
                }
                if (!tsNode) continue;
                parseTileset(*tsNode, tsxPath.parent_path().string(), firstgid, ts);
            } else {
                parseTileset(c, baseDir, firstgid, ts);
            }
            out.tilesets.push_back(std::move(ts));
        } else if (c.name == "layer") {
            TmxTileLayer layer;
            layer.name = c.attrOr("name");
            layer.width = toInt(c.attrOr("width", std::to_string(out.width).c_str()), out.width);
            layer.height = toInt(c.attrOr("height", std::to_string(out.height).c_str()), out.height);
            const XmlNode* data = c.child("data");
            if (!data) continue;
            std::string enc = data->attrOr("encoding");
            if (!enc.empty() && enc != "csv") {
                std::fprintf(stderr, "[tmx] layer '%s': unsupported encoding '%s'\n", layer.name.c_str(),
                             enc.c_str());
                continue;
            }
            layer.gids.assign((size_t)layer.width * (size_t)layer.height, 0u);
            size_t idx = 0;
            const std::string& csv = data->text;
            size_t i = 0;
            while (i < csv.size() && idx < layer.gids.size()) {
                while (i < csv.size() && (csv[i] < '0' || csv[i] > '9')) ++i;
                if (i >= csv.size()) break;
                unsigned long v = 0;
                while (i < csv.size() && csv[i] >= '0' && csv[i] <= '9') {
                    v = v * 10UL + (unsigned long)(csv[i] - '0');
                    ++i;
                }
                layer.gids[idx++] = (unsigned)(v & 0x1FFFFFFFUL);
            }
            out.tileLayers.push_back(std::move(layer));
        } else if (c.name == "objectgroup") {
            TmxObjectLayer ol;
            ol.name = c.attrOr("name");
            for (const auto& oc : c.children) {
                if (oc.name != "object") continue;
                TmxObject o;
                o.id = toInt(oc.attrOr("id", "0"));
                o.gid = (unsigned)(std::strtoul(oc.attrOr("gid", "0").c_str(), nullptr, 10) & 0x1FFFFFFFUL);
                o.name = oc.attrOr("name");
                o.type = oc.has("type") ? oc.attrOr("type") : oc.attrOr("class");
                o.x = toFloat(oc.attrOr("x", "0"));
                o.y = toFloat(oc.attrOr("y", "0"));
                o.width = toFloat(oc.attrOr("width", "0"));
                o.height = toFloat(oc.attrOr("height", "0"));
                o.rotation = toFloat(oc.attrOr("rotation", "0"));
                ol.objects.push_back(std::move(o));
            }
            out.objectLayers.push_back(std::move(ol));
        }
    }
    out.loaded = true;
    return true;
}

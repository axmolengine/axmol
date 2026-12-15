/****************************************************************************
 Copyright (c) 2014 cocos2d-x.org
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.

 https://axmol.dev/

 Permission is hereby granted, free of charge, to any person obtaining a copy
 of this software and associated documentation files (the "Software"), to deal
 in the Software without restriction, including without limitation the rights
 to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 copies of the Software, and to permit persons to whom the Software is
 furnished to do so, subject to the following conditions:

 The above copyright notice and this permission notice shall be included in
 all copies or substantial portions of the Software.

 THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 THE SOFTWARE.
 ****************************************************************************/

#include "Manifest.h"
#include "axmol/base/JsonWriter.h"

#include <fstream>
#include <stdio.h>

#define KEY_VERSION          "version"
#define KEY_PACKAGE_URL      "packageUrl"
#define KEY_MANIFEST_URL     "remoteManifestUrl"
#define KEY_VERSION_URL      "remoteVersionUrl"
#define KEY_GROUP_VERSIONS   "groupVersions"
#define KEY_ENGINE_VERSION   "engineVersion"
#define KEY_ASSETS           "assets"
#define KEY_COMPRESSED_FILES "compressedFiles"
#define KEY_SEARCH_PATHS     "searchPaths"

#define KEY_PATH             "path"
#define KEY_MD5              "md5"
#define KEY_GROUP            "group"
#define KEY_COMPRESSED       "compressed"
#define KEY_SIZE             "size"
#define KEY_COMPRESSED_FILE  "compressedFile"
#define KEY_DOWNLOAD_STATE   "downloadState"

NS_AX_EXT_BEGIN

static int cmpVersion(std::string_view v1, std::string_view v2)
{
    int i;
    int oct_v1[4] = {0}, oct_v2[4] = {0};
    int filled1 = sscanf(v1.data(), "%d.%d.%d.%d", &oct_v1[0], &oct_v1[1], &oct_v1[2], &oct_v1[3]);
    int filled2 = sscanf(v2.data(), "%d.%d.%d.%d", &oct_v2[0], &oct_v2[1], &oct_v2[2], &oct_v2[3]);

    if (filled1 == 0 || filled2 == 0)
    {
        return v1 != v2;  // strcmp(v1.data(), v2.data());
    }
    for (i = 0; i < 4; i++)
    {
        if (oct_v1[i] > oct_v2[i])
            return 1;
        else if (oct_v1[i] < oct_v2[i])
            return -1;
    }
    return 0;
}

Manifest::Manifest(std::string_view manifestUrl /* = ""*/)
    : _versionLoaded(false)
    , _loaded(false)
    , _manifestRoot("")
    , _remoteManifestUrl("")
    , _remoteVersionUrl("")
    , _version("")
    , _engineVer("")
{
    // Init variables
    _fileUtils = FileUtils::getInstance();
    if (!manifestUrl.empty())
        parse(manifestUrl);
}

bool Manifest::loadJson(std::string_view url, simdjson::dom::parser& parser, simdjson::dom::element& outDoc)
{
    clear();
    if (!_fileUtils->isFileExist(url))
        return false;

    simdjson::PaddedString content;
    _fileUtils->getContents(url, &content);
    if (content.size() == 0)
    {
        AXLOGD("Fail to retrieve local file content: {}\n", url);
        return false;
    }

    auto err = parser.parse(content).get(outDoc);
    if (err != simdjson::SUCCESS)
    {
        AXLOGD("File parse error {} ({})\n", static_cast<int>(err), simdjson::error_message(err));
        return false;
    }

    return outDoc.is_object();
}

void Manifest::parseVersion(std::string_view versionUrl)
{
    simdjson::dom::parser parser;
    simdjson::dom::element doc;
    if (loadJson(versionUrl, parser, doc))
    {
        loadVersion(doc);
    }
}

void Manifest::parse(std::string_view manifestUrl)
{
    simdjson::dom::parser parser;
    simdjson::dom::element doc;
    if (loadJson(manifestUrl, parser, doc))
    {
        // Register the local manifest root
        size_t found = manifestUrl.find_last_of("/\\");
        if (found != std::string::npos)
        {
            _manifestRoot = manifestUrl.substr(0, found + 1);
        }
        loadManifest(doc);
    }
}

bool Manifest::isVersionLoaded() const
{
    return _versionLoaded;
}
bool Manifest::isLoaded() const
{
    return _loaded;
}

bool Manifest::versionEquals(const Manifest* b) const
{
    // Check manifest version
    if (_version != b->getVersion())
    {
        return false;
    }
    // Check group versions
    else
    {
        std::vector<std::string> bGroups = b->getGroups();
        auto& bGroupVer                  = b->getGroupVerions();
        // Check group size
        if (bGroups.size() != _groups.size())
            return false;

        // Check groups version
        for (unsigned int i = 0; i < _groups.size(); ++i)
        {
            std::string gid = _groups[i];
            // Check group name
            if (gid != bGroups[i])
                return false;
            // Check group version
            if (_groupVer.at(gid) != bGroupVer.at(gid))
                return false;
        }
    }
    return true;
}

bool Manifest::versionGreater(
    const Manifest* b,
    const std::function<int(std::string_view versionA, std::string_view versionB)>& handle) const
{
    std::string_view localVersion = getVersion();
    std::string_view bVersion     = b->getVersion();
    bool greater;
    if (handle)
    {
        greater = handle(localVersion, bVersion) > 0;
    }
    else
    {
        greater = cmpVersion(localVersion, bVersion) > 0;
    }
    return greater;
}

tlx::string_map<Manifest::AssetDiff> Manifest::genDiff(const Manifest* b) const
{
    tlx::string_map<AssetDiff> diff_map;
    auto& bAssets = b->getAssets();

    std::string key;
    Asset valueA;
    Asset valueB;

    tlx::string_map<Asset>::const_iterator valueIt, it;
    for (it = _assets.begin(); it != _assets.end(); ++it)
    {
        key    = it->first;
        valueA = it->second;

        // Deleted
        valueIt = bAssets.find(key);
        if (valueIt == bAssets.cend())
        {
            AssetDiff diff;
            diff.asset = valueA;
            diff.type  = DiffType::DELETED;
            diff_map.emplace(key, diff);
            continue;
        }

        // Modified
        valueB = valueIt->second;
        if (valueA.md5 != valueB.md5)
        {
            AssetDiff diff;
            diff.asset = valueB;
            diff.type  = DiffType::MODIFIED;
            diff_map.emplace(key, diff);
        }
    }

    for (it = bAssets.begin(); it != bAssets.end(); ++it)
    {
        key    = it->first;
        valueB = it->second;

        // Added
        valueIt = _assets.find(key);
        if (valueIt == _assets.cend())
        {
            AssetDiff diff;
            diff.asset = valueB;
            diff.type  = DiffType::ADDED;
            diff_map.emplace(key, diff);
        }
    }

    return diff_map;
}

void Manifest::genResumeAssetsList(DownloadUnits* units) const
{
    for (auto it = _assets.begin(); it != _assets.end(); ++it)
    {
        Asset asset = it->second;

        if (asset.downloadState != DownloadState::SUCCESSED && asset.downloadState != DownloadState::UNMARKED)
        {
            DownloadUnit unit;
            unit.customId    = it->first;
            unit.srcUrl      = _packageUrl + asset.path;
            unit.storagePath = _manifestRoot + asset.path;
            unit.size        = asset.size;
            units->emplace(unit.customId, unit);
        }
    }
}

std::vector<std::string> Manifest::getSearchPaths() const
{
    std::vector<std::string> searchPaths;
    searchPaths.emplace_back(_manifestRoot);

    for (int i = (int)_searchPaths.size() - 1; i >= 0; i--)
    {
        std::string path = _searchPaths[i];
        if (!path.empty() && path[path.size() - 1] != '/')
            path.push_back('/');
        path = _manifestRoot + path;
        searchPaths.emplace_back(path);
    }
    return searchPaths;
}

void Manifest::prependSearchPaths()
{
    std::vector<std::string> searchPaths    = FileUtils::getInstance()->getSearchPaths();
    std::vector<std::string>::iterator iter = searchPaths.begin();
    bool needChangeSearchPaths              = false;
    if (std::find(searchPaths.begin(), searchPaths.end(), _manifestRoot) == searchPaths.end())
    {
        searchPaths.insert(iter, _manifestRoot);
        needChangeSearchPaths = true;
    }

    for (int i = (int)_searchPaths.size() - 1; i >= 0; i--)
    {
        std::string path = _searchPaths[i];
        if (!path.empty() && path[path.size() - 1] != '/')
            path.push_back('/');
        path = _manifestRoot + path;
        iter = searchPaths.begin();
        searchPaths.insert(iter, path);
        needChangeSearchPaths = true;
    }
    if (needChangeSearchPaths)
    {
        FileUtils::getInstance()->setSearchPaths(searchPaths);
    }
}

std::string_view Manifest::getPackageUrl() const
{
    return _packageUrl;
}

std::string_view Manifest::getManifestFileUrl() const
{
    return _remoteManifestUrl;
}

std::string_view Manifest::getVersionFileUrl() const
{
    return _remoteVersionUrl;
}

std::string_view Manifest::getVersion() const
{
    return _version;
}

const std::vector<std::string>& Manifest::getGroups() const
{
    return _groups;
}

const tlx::string_map<std::string>& Manifest::getGroupVerions() const
{
    return _groupVer;
}

std::string_view Manifest::getGroupVersion(std::string_view group) const
{
    return _groupVer.at(group);
}

const tlx::string_map<Manifest::Asset>& Manifest::getAssets() const
{
    return _assets;
}

void Manifest::setAssetDownloadState(std::string_view key, const Manifest::DownloadState& state)
{
    auto valueIt = _assets.find(key);
    if (valueIt != _assets.end())
    {
        valueIt.value().downloadState = state;
    }
}

void Manifest::clear()
{
    if (_versionLoaded || _loaded)
    {
        _groups.clear();
        _groupVer.clear();

        _remoteManifestUrl = "";
        _remoteVersionUrl  = "";
        _version           = "";
        _engineVer         = "";

        _versionLoaded = false;
    }

    if (_loaded)
    {
        _assets.clear();
        _searchPaths.clear();
        _loaded = false;
    }
}

Manifest::Asset Manifest::parseAsset(std::string_view path, const simdjson::dom::element& json)
{
    Asset asset;
    asset.path          = path;
    asset.compressed    = false;
    asset.size          = 0;
    asset.downloadState = DownloadState::UNMARKED;

    simdjson::dom::object obj;
    if (json.get_object().get(obj) != simdjson::SUCCESS)
        return asset;

    std::string_view sv;
    if (obj[KEY_MD5].get_string().get(sv) == simdjson::SUCCESS)
        asset.md5 = sv;

    if (obj[KEY_PATH].get_string().get(sv) == simdjson::SUCCESS)
        asset.path = sv;

    bool compressed = false;
    if (obj[KEY_COMPRESSED].get_bool().get(compressed) == simdjson::SUCCESS)
        asset.compressed = compressed;

    double sz = 0.0;
    if (obj[KEY_SIZE].get_double().get(sz) == simdjson::SUCCESS)
        asset.size = static_cast<float>(sz);

    int64_t dlState = 0;
    if (obj[KEY_DOWNLOAD_STATE].get_int64().get(dlState) == simdjson::SUCCESS)
        asset.downloadState = static_cast<int>(dlState);

    return asset;
}

void Manifest::loadVersion(const simdjson::dom::element& json)
{
    simdjson::dom::object obj;
    if (json.get_object().get(obj) != simdjson::SUCCESS)
        return;

    std::string_view sv;
    // Retrieve remote manifest url
    if (obj[KEY_MANIFEST_URL].get_string().get(sv) == simdjson::SUCCESS)
        _remoteManifestUrl = sv;

    // Retrieve remote version url
    if (obj[KEY_VERSION_URL].get_string().get(sv) == simdjson::SUCCESS)
        _remoteVersionUrl = sv;

    // Retrieve local version
    if (obj[KEY_VERSION].get_string().get(sv) == simdjson::SUCCESS)
        _version = sv;

    // Retrieve local group version
    simdjson::dom::object groupVers;
    if (obj[KEY_GROUP_VERSIONS].get_object().get(groupVers) == simdjson::SUCCESS)
    {
        for (auto [k, v] : groupVers)
        {
            std::string group{k};
            std::string version = "0";
            std::string_view verSv;
            if (v.get_string().get(verSv) == simdjson::SUCCESS)
                version = verSv;
            _groups.emplace_back(group);
            _groupVer.emplace(std::move(group), std::move(version));
        }
    }

    // Retrieve local engine version
    if (obj[KEY_ENGINE_VERSION].get_string().get(sv) == simdjson::SUCCESS)
        _engineVer = sv;

    _versionLoaded = true;
}

void Manifest::loadManifest(const simdjson::dom::element& json)
{
    loadVersion(json);

    simdjson::dom::object obj;
    if (json.get_object().get(obj) != simdjson::SUCCESS)
        return;

    // Retrieve package url
    std::string_view sv;
    if (obj[KEY_PACKAGE_URL].get_string().get(sv) == simdjson::SUCCESS)
    {
        _packageUrl = sv;
        // Append automatically "/"
        if (!_packageUrl.empty() && _packageUrl[_packageUrl.size() - 1] != '/')
        {
            _packageUrl.push_back('/');
        }
    }

    // Retrieve all assets
    simdjson::dom::object assets;
    if (obj[KEY_ASSETS].get_object().get(assets) == simdjson::SUCCESS)
    {
        for (auto [k, v] : assets)
        {
            std::string key{k};
            Asset asset = parseAsset(key, v);
            _assets.emplace(std::move(key), std::move(asset));
        }
    }

    // Retrieve all search paths
    simdjson::dom::array paths;
    if (obj[KEY_SEARCH_PATHS].get_array().get(paths) == simdjson::SUCCESS)
    {
        for (auto item : paths)
        {
            std::string_view pathSv;
            if (item.get_string().get(pathSv) == simdjson::SUCCESS)
                _searchPaths.emplace_back(pathSv);
        }
    }

    _loaded = true;
}

void Manifest::saveToFile(std::string_view filepath)
{
    JsonWriter<true> writer;
    writer.writeStartObject();

    if (!_packageUrl.empty())
        writer.writeString(KEY_PACKAGE_URL, _packageUrl);
    if (!_remoteManifestUrl.empty())
        writer.writeString(KEY_MANIFEST_URL, _remoteManifestUrl);
    if (!_remoteVersionUrl.empty())
        writer.writeString(KEY_VERSION_URL, _remoteVersionUrl);
    if (!_version.empty())
        writer.writeString(KEY_VERSION, _version);
    if (!_engineVer.empty())
        writer.writeString(KEY_ENGINE_VERSION, _engineVer);

    if (!_groupVer.empty())
    {
        writer.writeStartObject(KEY_GROUP_VERSIONS);
        for (const auto& [group, ver] : _groupVer)
            writer.writeString(group, ver);
        writer.writeEndObject();
    }

    if (!_assets.empty())
    {
        writer.writeStartObject(KEY_ASSETS);
        for (const auto& [key, asset] : _assets)
        {
            writer.writeStartObject(key);
            if (asset.path != key)
                writer.writeString(KEY_PATH, asset.path);
            writer.writeString(KEY_MD5, asset.md5);
            if (asset.compressed)
                writer.writeBool(KEY_COMPRESSED, asset.compressed);
            if (asset.size != 0.0f)
                writer.writeNumber(KEY_SIZE, asset.size);
            if (asset.downloadState != DownloadState::UNMARKED)
                writer.writeNumber(KEY_DOWNLOAD_STATE, asset.downloadState);
            writer.writeEndObject();
        }
        writer.writeEndObject();
    }

    if (!_searchPaths.empty())
    {
        writer.writeStartArray(KEY_SEARCH_PATHS);
        for (const auto& path : _searchPaths)
            writer.writeStringValue(path);
        writer.writeEndArray();
    }

    writer.writeEndObject();

    FileUtils::getInstance()->writeStringToFile(static_cast<std::string_view>(writer), filepath);
}

NS_AX_EXT_END

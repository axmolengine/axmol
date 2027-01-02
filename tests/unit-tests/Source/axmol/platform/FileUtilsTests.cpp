/****************************************************************************
 Copyright (c) 2017-2018 Xiamen Yaji Software Co., Ltd.
 Copyright (c) 2019-present Simdsoft Limited.

 https://axmol.dev/

 SPDX-License-Identifier: MIT
 ****************************************************************************/

#include <doctest.h>
#include "TestUtils.h"
#include "axmol/platform/FileUtils.h"

using namespace ax;

namespace
{
// A stream of fixed content, as from a package. Its reads stop at `readable` bytes, or fail if that is negative.
class MemoryStream : public IFileStream
{
public:
    MemoryStream(std::string_view content, int readable) : _content(content), _readable(readable) {}

    bool open(std::string_view, Mode) override { return false; }
    int close() override { return 0; }
    int64_t seek(int64_t, int) const override { return -1; }
    int read(void* buf, unsigned int size) const override
    {
        if (_readable < 0)
            return -1;
        const auto count = (std::min)(size, static_cast<unsigned int>(_readable));
        memcpy(buf, _content.data(), count);
        return static_cast<int>(count);
    }
    int write(const void*, unsigned int) const override { return -1; }
    int64_t tell() const override { return -1; }
    int64_t size() const override { return static_cast<int64_t>(_content.size()); }
    bool isOpen() const override { return true; }

private:
    std::string_view _content;
    int _readable;
};

// Has files that only openFileStream knows about
class StreamFileUtils : public FileUtils
{
public:
    static constexpr std::string_view Content = "Hello stream";

    std::unique_ptr<IFileStream> openFileStream(std::string_view path, IFileStream::Mode) const override
    {
        if (path == "/stream/good")
            return std::make_unique<MemoryStream>(Content, static_cast<int>(Content.size()));
        if (path == "/stream/short")
            return std::make_unique<MemoryStream>(Content, 5);
        if (path == "/stream/broken")
            return std::make_unique<MemoryStream>(Content, -1);
        return nullptr;
    }

    std::string getWritablePath() const override { return "/"; }
    std::string getNativeWritableAbsolutePath() const override { return "/"; }
    bool createDirectories(std::string_view) const override { return false; }
    bool removeDirectory(std::string_view) const override { return false; }
    bool removeFile(std::string_view) const override { return false; }
    bool renameFile(std::string_view, std::string_view, std::string_view) const override { return false; }
    bool renameFile(std::string_view, std::string_view) const override { return false; }
    int64_t getFileSize(std::string_view) const override { return -1; }

protected:
    bool isFileExistInternal(std::string_view) const override { return false; }
    bool isDirectoryExistInternal(std::string_view) const override { return false; }
};

// Uses a StreamFileUtils until the end of the scope, then the platform's own again
struct StreamFileUtilsScope
{
    StreamFileUtilsScope() : searchPaths(FileUtils::getInstance()->getSearchPaths())
    {
        FileUtils::setDelegate(new StreamFileUtils());
    }
    ~StreamFileUtilsScope()
    {
        FileUtils::setDelegate(nullptr);
        FileUtils::getInstance()->setSearchPaths(searchPaths);
    }

    std::vector<std::string> searchPaths;
};
}  // namespace

TEST_SUITE("platform/FileUtils")
{
    // !!!Don't invoke FileUtils::getInstacne at here, it's dangerous due to
    // The test suite function will invoke before entrypoint `main`, it will cause
    // crash on Linux(maybe others), crt not initalized properly yet.
#define fu FileUtils::getInstance()

    TEST_CASE("getWritablePath")
    {
        REQUIRE(not fu->getWritablePath().empty());
        REQUIRE(fu->getWritablePath().back() == '/');
    }

    TEST_CASE("getDefaultResourceRootPath")
    {
        REQUIRE(not fu->getDefaultResourceRootPath().empty());
        REQUIRE(fu->getDefaultResourceRootPath().back() == '/');
    }

    TEST_CASE("fullPathForDirectory")
    {
        CHECK(fu->fullPathForDirectory("") == "");

        CHECK(fu->fullPathForDirectory("doesnt_exist") == "");
        CHECK(fu->fullPathForDirectory("/doesnt_exist") == "/doesnt_exist/");

        auto path = fu->fullPathForDirectory("text");
        REQUIRE(not path.empty());
        CHECK(path.back() == '/');
        CHECK(fu->isAbsolutePath(path));

        CHECK(fu->fullPathForDirectory(path) == path);
    }

    TEST_CASE("path_ops")
    {
        CHECK(FileUtils::getPathDirName("a/b/c.txt") == "a/b");
        CHECK(FileUtils::getPathBaseName("a/b/c.txt") == "c.txt");
        CHECK(FileUtils::getPathBaseNameNoExtension("a/b/c.txt") == "c");
        CHECK(FileUtils::getPathBaseNameNoExtension("a/b/c") == "c");
        CHECK(FileUtils::getPathBaseNameNoExtension("abc.txt") == "abc");
        CHECK(FileUtils::getPathBaseNameNoExtension("a/b/c.txt.bytes") == "c.txt");
    }

    TEST_CASE("search_paths")
    {
        fu->purgeCachedEntries();

        SUBCASE("addSearchPath")
        {
            auto originalSearchPaths = fu->getOriginalSearchPaths();

            CHECK(fu->fullPathForFilename("123.txt") == "");

            auto path = fu->fullPathForDirectory("text");
            REQUIRE(not path.empty());

            fu->addSearchPath(path);
            CHECK(fu->fullPathForFilename("123.txt") == path + "123.txt");

            fu->setSearchPaths(originalSearchPaths);
            CHECK(fu->fullPathForFilename("123.txt") == "");
        }

        SUBCASE("setDefaultResourceRootPath")
        {
            auto originalDefaultResourceRootPath = fu->getDefaultResourceRootPath();

            REQUIRE(not originalDefaultResourceRootPath.empty());

            CHECK(fu->fullPathForFilename("123.txt") == "");

            fu->setDefaultResourceRootPath(originalDefaultResourceRootPath + "text");
            CHECK(fu->fullPathForFilename("123.txt") == originalDefaultResourceRootPath + "text/123.txt");

            fu->setDefaultResourceRootPath(originalDefaultResourceRootPath);
            CHECK(fu->fullPathForFilename("123.txt") == "");
        }
    }

    TEST_CASE("isFileExist" * doctest::timeout(10))
    {
        CHECK(fu->isFileExist("text/123.txt"));
        CHECK(fu->isFileExist(fu->fullPathForFilename("text/123.txt")));
        CHECK(not fu->isFileExist("text/doesnt_exist.txt"));
        CHECK(not fu->isFileExist("/text/doesnt_exist"));
        CHECK(not fu->isFileExist("text"));
        CHECK(not fu->isFileExist(fu->fullPathForDirectory("text")));
    }

    TEST_CASE("isDirectoryExist")
    {
        CHECK(fu->isDirectoryExist("text"));
        CHECK(fu->isDirectoryExist(fu->fullPathForDirectory("text")));
        CHECK(not fu->isDirectoryExist("doesnt_exist"));
        CHECK(not fu->isDirectoryExist("/doesnt_exist"));
        CHECK(not fu->isDirectoryExist("text/123.txt"));
        CHECK(not fu->isDirectoryExist(fu->fullPathForFilename("text/123.txt")));
    }

    TEST_CASE("getFileSize")
    {
        CHECK(fu->getFileSize(fu->fullPathForFilename("text/123.txt")) == 3);
        CHECK(fu->getFileSize(fu->fullPathForFilename("text/hello.txt")) == 12);
        CHECK(fu->getFileSize("text/doesnt_exist.txt") == -1);
    }

    TEST_CASE("renameFile")
    {
        auto file1 = fu->getWritablePath() + "__test1.txt";
        auto file2 = fu->getWritablePath() + "__test2.txt";

        if (fu->isFileExist(file1))
            REQUIRE(fu->removeFile(file1));
        if (fu->isFileExist(file2))
            REQUIRE(fu->removeFile(file2));

        REQUIRE(fu->writeStringToFile("Hello!", file1));
        REQUIRE(fu->isFileExist(file1));

        REQUIRE(fu->renameFile(fu->getWritablePath(), "__test1.txt", "__test2.txt"));
        CHECK(not fu->isFileExist(file1));
        CHECK(fu->isFileExist(file2));
    }

    TEST_CASE("removeFile")
    {
        auto file = fu->getWritablePath() + "__test.txt";

        if (fu->isFileExist(file))
            REQUIRE(fu->removeFile(file));

        REQUIRE(not fu->isFileExist(file));
        REQUIRE(fu->writeStringToFile("Hello!", file));
        REQUIRE(fu->isFileExist(file));

        SUBCASE("normal")
        {
            CHECK(fu->removeFile(file));
            CHECK(not fu->isFileExist(file));
            CHECK(not fu->removeFile(file));
        }
    }

    TEST_CASE("file_ops")
    {
        auto file1 = fu->getWritablePath() + "__test1.txt";
        auto file2 = fu->getWritablePath() + "__test2.txt";

        if (fu->isFileExist(file1))
            REQUIRE(fu->removeFile(file1));
        if (fu->isFileExist(file2))
            REQUIRE(fu->removeFile(file2));

        REQUIRE(not fu->isFileExist(file1));
        REQUIRE(not fu->isFileExist(file2));

        SUBCASE("writeStringToFile,getStringFromFile")
        {
            REQUIRE(fu->writeStringToFile("Hello!", file1));
            CHECK(fu->getStringFromFile(file1) == "Hello!");
            REQUIRE(fu->removeFile(file1));

            CHECK(not fu->removeFile(file1));
        }
    }

    TEST_CASE("dir_ops")
    {
        auto dir     = fu->getWritablePath() + "__test_dir/";
        auto subdirs = dir + "dir1/dir2/";

        if (fu->isDirectoryExist(dir))
            REQUIRE(fu->removeDirectory(dir));

        SUBCASE("createDirectory,removeDirectory,isDirectoryExist")
        {
            REQUIRE(not fu->isDirectoryExist(dir));
            REQUIRE(fu->createDirectories(subdirs));
            REQUIRE(fu->isDirectoryExist(dir));
            REQUIRE(fu->isDirectoryExist(subdirs));
            REQUIRE(fu->removeDirectory(dir));
            CHECK(not fu->isDirectoryExist(dir));
        }
    }

    TEST_CASE("ResizableBufferAdapter")
    {
        tlx::byte_buffer buffer;

        fu->getContents("text/123.txt", &buffer);
        REQUIRE(buffer.size() == 3);
        CHECK(buffer[0] == '1');
        CHECK(buffer[1] == '2');
        CHECK(buffer[2] == '3');

        fu->getContents("text/hello.txt", &buffer);
        REQUIRE(buffer.size() == 12);
        auto expected = std::string_view("Hello world!");
        for (size_t i = 0; i < expected.size(); ++i)
            CHECK(buffer[i] == expected[i]);
    }

    TEST_CASE("getContents")
    {
        static const std::string FileErrors[] = {
            "OK", "NotExists", "OpenFailed", "ReadFailed", "NotInitialized", "TooLarge", "ObtainSizeFailed",
        };

        auto file                = "text/binary.bin";
        std::vector<char> binary = {'\r', '\n', '\r', '\n', '\0', '\0', '\r', '\n'};
        std::string text(binary.begin(), binary.end());

        SUBCASE("requirements")
        {
            REQUIRE(fu->isFileExist(file));
        }

        SUBCASE("string")
        {
            std::string bs;
            REQUIRE(fu->getContents(file, &bs) == FileUtils::Status::OK);
            CHECK(bs.size() == binary.size());
            CHECK(bs == text);
        }

        SUBCASE("getStringFromFile")
        {
            std::string ts = fu->getStringFromFile(file);
            CHECK(ts.size() == binary.size());
            CHECK(ts == text);
        }

        SUBCASE("vector")
        {
            std::vector<int> vbuf;
            REQUIRE(fu->getContents(file, &vbuf) == FileUtils::Status::OK);
            CHECK(vbuf.size() == binary.size() / sizeof(int));
            CHECK(memcmp(vbuf.data(), binary.data(), binary.size()) == 0);
        }

        SUBCASE("Data")
        {
            Data dbuf;
            REQUIRE(fu->getContents(file, &dbuf) == FileUtils::Status::OK);
            CHECK(dbuf.getSize() == binary.size());
            CHECK(std::equal(dbuf.getBytes(), dbuf.getBytes() + dbuf.getSize(), binary.begin()));
        }
    }

    TEST_CASE("getContents_uses_openFileStream")
    {
        StreamFileUtilsScope scope;

        std::string text;
        CHECK(fu->getContents("/stream/good", &text) == FileUtils::Status::OK);
        CHECK(text == StreamFileUtils::Content);
        CHECK(fu->getStringFromFile("/stream/good") == StreamFileUtils::Content);
        CHECK(fu->getDataFromFile("/stream/good").getSize() == StreamFileUtils::Content.size());

        CHECK(fu->getContents("/stream/missing", &text) == FileUtils::Status::OpenFailed);
    }

    TEST_CASE("getContents_read_errors")
    {
        StreamFileUtilsScope scope;

        SUBCASE("vector")
        {
            std::vector<char> buffer;
            CHECK(fu->getContents("/stream/broken", &buffer) == FileUtils::Status::ReadFailed);
            CHECK(buffer.empty());
        }

        SUBCASE("string")
        {
            std::string buffer;
            CHECK(fu->getContents("/stream/broken", &buffer) == FileUtils::Status::ReadFailed);
            CHECK(buffer.empty());
        }

        SUBCASE("Data")
        {
            Data buffer;
            CHECK(fu->getContents("/stream/broken", &buffer) == FileUtils::Status::ReadFailed);
            CHECK(buffer.isNull());
        }

        SUBCASE("short read")
        {
            std::string buffer;
            CHECK(fu->getContents("/stream/short", &buffer) == FileUtils::Status::ReadFailed);
            CHECK(buffer == "Hello");
        }
    }

    TEST_CASE("write_data")
    {
        auto file = fu->getWritablePath() + "__test.txt";

        if (fu->isFileExist(file))
            REQUIRE(fu->removeFile(file));

        SUBCASE("writeDataToFile")
        {
            std::string writeDataStr = "Hello World!";
            Data writeData;
            writeData.copy((unsigned char*)writeDataStr.c_str(), writeDataStr.size());

            REQUIRE(fu->writeDataToFile(writeData, file));
            REQUIRE(fu->isFileExist(file));
            CHECK(fu->getStringFromFile(file) == writeDataStr);
            fu->removeFile(file);
        }

        SUBCASE("getDataFromFile")
        {
            Data readData = FileUtils::getInstance()->getDataFromFile("text/hello.txt");
            REQUIRE(not readData.isNull());
            CHECK(readData.getSize() == 12);
            CHECK(std::equal(readData.getBytes(), readData.getBytes() + readData.getSize(), "Hello world!"));
        }
    }

    TEST_CASE("ValueMap")
    {
        auto file = fu->getWritablePath() + "__test.txt";

        if (fu->isFileExist(file))
            REQUIRE(fu->removeFile(file));

        ValueMap valueMap;
        {
            ValueMap mapInValueMap;
            mapInValueMap["string1"] = "string in dictInMap key 0";
            mapInValueMap["string2"] = "string in dictInMap key 1";
            mapInValueMap["none"].getType();

            valueMap["data0"] = Value(mapInValueMap);

            valueMap["data1"] = Value("string in array");

            ValueVector arrayInMap;
            arrayInMap.emplace_back(Value("string 0 in arrayInMap"));
            arrayInMap.emplace_back(Value("string 1 in arrayInMap"));
            valueMap["data2"] = arrayInMap;

            // add boolean to the plist
            auto booleanObject = Value(true);
            valueMap["data3"]  = booleanObject;

            // add integer to the plist
            auto intObject    = Value(1024);
            valueMap["data4"] = intObject;

            // add float to the plist
            auto floatObject  = Value(1024.125f);
            valueMap["data5"] = floatObject;

            // add double to the plist
            auto doubleObject = Value(1024.5);
            valueMap["data6"] = doubleObject;
        }

        REQUIRE(fu->writeValueMapToFile(valueMap, file));

        ValueMap readValueMap = FileUtils::getInstance()->getValueMapFromFile(file);
        REQUIRE(not readValueMap.empty());

        CHECK(readValueMap.size() == 7);
        CHECK(readValueMap["data0"].getType() == Value::Type::MAP);
        CHECK(readValueMap["data1"].getType() == Value::Type::STRING);
        CHECK(readValueMap["data2"].getType() == Value::Type::VECTOR);
        CHECK(readValueMap["data3"].getType() == Value::Type::BOOLEAN);
        CHECK(readValueMap["data4"].getType() == Value::Type::INTEGER);
        CHECK(readValueMap["data5"].getType() == Value::Type::DOUBLE);
        CHECK(readValueMap["data6"].getType() == Value::Type::DOUBLE);

        auto mapInMap = readValueMap["data0"].asValueMap();
        CHECK(mapInMap["string1"].asString() == "string in dictInMap key 0");
        CHECK(mapInMap["string2"].asString() == "string in dictInMap key 1");

        CHECK(readValueMap["data1"].asString() == "string in array");

        auto arrayInMap = readValueMap["data2"].asValueVector();
        CHECK(arrayInMap.at(0).asString() == "string 0 in arrayInMap");
        CHECK(arrayInMap.at(1).asString() == "string 1 in arrayInMap");

        CHECK(readValueMap["data3"].asBool() == true);
        CHECK(readValueMap["data4"].asInt() == 1024);
        CHECK(readValueMap["data5"].asFloat() == 1024.125f);
        CHECK(readValueMap["data6"].asDouble() == 1024.5);

        CHECK(fu->removeFile(file));
    }

    TEST_CASE("ValueVector")
    {
        auto file = fu->getWritablePath() + "__test.txt";

        if (fu->isFileExist(file))
            REQUIRE(fu->removeFile(file));

        ValueVector valueVector;
        {
            ValueMap mapInArray;
            mapInArray["string1"] = "string in dictInArray key 0";
            mapInArray["string2"] = "string in dictInArray key 1";
            valueVector.emplace_back(Value(mapInArray));

            valueVector.emplace_back(Value("string in array"));

            ValueVector arrayInArray;
            arrayInArray.emplace_back(Value("string 0 in arrayInArray"));
            arrayInArray.emplace_back(Value("string 1 in arrayInArray"));
            valueVector.emplace_back(Value(arrayInArray));

            // add boolean to the plist
            auto booleanObject = Value(true);
            valueVector.emplace_back(booleanObject);

            // add integer to the plist
            auto intObject = Value(1024);
            valueVector.emplace_back(intObject);

            // add float to the plist
            auto floatObject = Value(1024.125f);
            valueVector.emplace_back(floatObject);

            // add double to the plist
            auto doubleObject = Value(1024.5);
            valueVector.emplace_back(doubleObject);
        }

        REQUIRE(fu->writeValueVectorToFile(valueVector, file));

        ValueVector readValueVector = FileUtils::getInstance()->getValueVectorFromFile(file);
        REQUIRE(not readValueVector.empty());

        CHECK(readValueVector.size() == 7);
        CHECK(readValueVector.at(0).getType() == Value::Type::MAP);
        CHECK(readValueVector.at(1).getType() == Value::Type::STRING);
        CHECK(readValueVector.at(2).getType() == Value::Type::VECTOR);
        CHECK(readValueVector.at(3).getType() == Value::Type::BOOLEAN);
        CHECK(readValueVector.at(4).getType() == Value::Type::INTEGER);
        CHECK(readValueVector.at(5).getType() == Value::Type::DOUBLE);
        CHECK(readValueVector.at(6).getType() == Value::Type::DOUBLE);

        auto mapInArray = readValueVector.at(0).asValueMap();
        CHECK(mapInArray["string1"].asString() == "string in dictInArray key 0");
        CHECK(mapInArray["string2"].asString() == "string in dictInArray key 1");

        CHECK(readValueVector.at(1).asString() == "string in array");

        auto arrayInArray = readValueVector.at(2).asValueVector();
        CHECK(arrayInArray.at(0).asString() == "string 0 in arrayInArray");
        CHECK(arrayInArray.at(1).asString() == "string 1 in arrayInArray");

        CHECK(readValueVector.at(3).asBool() == true);
        CHECK(readValueVector.at(4).asInt() == 1024);
        CHECK(readValueVector.at(5).asFloat() == 1024.125f);
        CHECK(readValueVector.at(6).asDouble() == 1024.5);

        REQUIRE(fu->removeFile(file));
    }

    TEST_CASE("unicode")
    {
        auto dir      = fu->getWritablePath() + "中文路径/";
        auto filename = dir + "测试文件.test";

        if (fu->isDirectoryExist(dir))
            REQUIRE(fu->removeDirectory(dir));
        if (fu->isFileExist(filename))
            REQUIRE(fu->removeFile(filename));

        REQUIRE(not fu->isDirectoryExist(dir));
        REQUIRE(fu->createDirectories(dir));
        REQUIRE(fu->isDirectoryExist(dir));

        std::string writeDataStr = " 测试字符串.";

        REQUIRE(not fu->isFileExist(filename));
        REQUIRE(fu->writeStringToFile(writeDataStr, filename));
        REQUIRE(fu->isFileExist(filename));
        CHECK(fu->getStringFromFile(filename) == writeDataStr);

        REQUIRE(fu->removeFile(filename));
        CHECK(not fu->isFileExist(filename));

        REQUIRE(fu->removeDirectory(dir));
        CHECK(not fu->isDirectoryExist(dir));
    }

    TEST_CASE("listFiles")
    {
        auto list = fu->listFiles("text");
        std::sort(list.begin(), list.end());
        auto path = fu->fullPathForDirectory("text");

        CHECK(list.size() == 3);
        CHECK(list[0] == path + "123.txt");
        CHECK(list[1] == path + "binary.bin");
        CHECK(list[2] == path + "hello.txt");
    }
}

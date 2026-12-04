/****************************************************************************
 Copyright (c) 2012 cocos2d-x.org
 Copyright (c) 2013-2016 Chukong Technologies Inc.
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

#include "DownloaderTest.h"

#include "../../testResource.h"

#include "axmol/ui/LoadingBar.h"
#include "axmol/ui/Button.h"
#include "axmol/network/Downloader.h"

#include "axmol/tlx/format.hpp"

using namespace ax;

// clang-format off
std::string_view sBigFileDigest = "d42b00a4fbfef44e8ab38a56c2028a5e";
static const char* sURLList[] = {
    "https://axmol.dev/assets/img/splash_white.png",
    "https://axmol.dev/assets/img/logo.png",
    "https://axmol.dev/assets/img/no_exist.txt",  // try to download no exist file
    "https://github.com/axmolengine/axmol/releases/download/v2.1.5/axmol-2.1.5.zip"
};
// clang-format on
const static int sListSize              = (sizeof(sURLList) / sizeof(sURLList[0]));
static const char* sNameList[sListSize] = {
    "splash_white.png",
    "logo.png",
    "inexist file",
    "big file",
};

struct DownloaderTest : public TestCase
{
    CREATE_FUNC(DownloaderTest);

    virtual std::string title() const override { return "Downloader Test"; }

    std::unique_ptr<network::Downloader> downloader;

    DownloaderTest() { downloader.reset(new network::Downloader()); }

    enum
    {
        TAG_TITLE = 1,
        TAG_BUTTON,
        TAG_PROGRESS_BAR,
        TAG_STATUS,
        TAG_SPRITE,
    };

    Node* createDownloadView(const char* name, const ax::ui::Button::ClickEventHandler& callback)
    {
        Size viewSize(220, 120);
        float margin = 5;

        // create background
        auto bg = ui::Scale9Sprite::createWithSpriteFrameName("button_actived.png");
        bg->setContentSize(viewSize);

        // add a title on the top
        auto title = Label::createWithTTF(name, "fonts/arial.ttf", 16);
        title->setTag(TAG_TITLE);
        title->setAnchorPoint(Vec2(0.5f, 1.0f));
        title->setPosition(viewSize.width / 2, viewSize.height - margin);
        bg->addChild(title, 10);

        // add a button on the bottom
        auto btn = ui::Button::create("cocosui/animationbuttonnormal.png", "cocosui/animationbuttonpressed.png");
        btn->setTag(TAG_BUTTON);
        btn->setTitleText("Download");
        btn->setAnchorPoint(Vec2(0.5f, 0.0f));
        btn->setPosition(Vec2(viewSize.width / 2, margin));
        btn->addClickEventListener(callback);
        bg->addChild(btn, 10);

        // add a progress bar
        auto bar = ui::LoadingBar::create("ccs-res/cocosui/sliderProgress.png");
        bar->setTag(TAG_PROGRESS_BAR);
        bar->setAutoSize(true);
        bar->setAnchorPoint(Vec2(0.5f, 0.0f));
        bar->setContentSize(Size(viewSize.width - margin * 2, btn->getContentSize().height));
        bar->setPosition(btn->getPosition());
        bar->setVisible(false);
        bg->addChild(bar, 10);

        // add a status label
        auto label = Label::createWithTTF("", "fonts/arial.ttf", 14);
        label->setTag(TAG_STATUS);
        label->setAnchorPoint(Vec2(0.5f, 0.5f));
        label->setPosition(Vec2(viewSize.width / 2, viewSize.height / 2));
        label->setContentSize(Size(viewSize.width, 0.0f));
        label->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        label->setDimensions(viewSize.width, viewSize.height);
        bg->addChild(label, 20);

        return bg;
    }

    static auto format_byte_per_sec(double speedInBytes, char* buf, size_t buf_len)
    {
        double speedInBits = speedInBytes;
        if (speedInBits < 1024)
            return fmt::format_to_n(buf, buf_len, "{:g}B", speedInBits);
        else if (speedInBits < 1024 * 1024)
            return fmt::format_to_n(buf, buf_len, "{:.1f}KB", speedInBits / 1024);
        else if (speedInBits < 1024 * 1024 * 1024)
            return fmt::format_to_n(buf, buf_len, "{:.1f}MB", speedInBits / 1024 / 1024);
        else
            return fmt::format_to_n(buf, buf_len, "{:.1f}GB", speedInBits / 1024 / 1024 / 1024);
    }

    virtual void onEnter() override
    {
        TestCase::onEnter();
        _restartTestItem->setVisible(true);

        SpriteFrameCache::getInstance()->addSpriteFramesWithFile(s_s9s_ui_plist);

        // add four download view in test case
        Node* topRightView = createDownloadView(sNameList[0], [this](Object*) {
            auto view   = this->getChildByName(sNameList[0]);
            auto sprite = view->getChildByTag(TAG_SPRITE);
            if (sprite)
            {
                sprite->removeFromParentAndCleanup(true);
            }
            auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
            btn->setEnabled(false);
            // btn->setVisible(false);
            auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
            bar->setPercent(0);
            bar->setVisible(true);
            this->downloader->createDownloadDataTask(sURLList[0], sNameList[0]);
        });
        topRightView->setName(sNameList[0]);
        topRightView->setAnchorPoint(Vec2(0, 0));
        topRightView->setPosition(VisibleRect::center());
        this->addChild(topRightView);

        Node* topLeftView = createDownloadView(sNameList[1], [this](Object*) {
            auto view   = this->getChildByName(sNameList[1]);
            auto sprite = view->getChildByTag(TAG_SPRITE);
            if (sprite)
            {
                sprite->removeFromParentAndCleanup(true);
            }
            auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
            btn->setEnabled(false);
            // btn->setVisible(false);
            auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
            bar->setPercent(0);
            bar->setVisible(true);
            bar->setEnabled(true);
            this->downloader->createDownloadDataTask(sURLList[1], sNameList[1]);
        });
        topLeftView->setName(sNameList[1]);
        topLeftView->setAnchorPoint(Vec2(1.0f, 0.0f));
        topLeftView->setPosition(VisibleRect::center());
        this->addChild(topLeftView);

        Node* bottomLeftView = createDownloadView(sNameList[2], [this](Object*) {
            auto view   = this->getChildByName(sNameList[2]);
            auto sprite = view->getChildByTag(TAG_SPRITE);
            if (sprite)
            {
                sprite->removeFromParentAndCleanup(true);
            }
            auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
            btn->setEnabled(false);
            // btn->setVisible(false);
            auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
            bar->setPercent(0);
            bar->setVisible(true);
            bar->setEnabled(true);
            auto path = FileUtils::getInstance()->getWritablePath() + "CppTests/DownloaderTest/" + sNameList[2];
            this->downloader->createDownloadFileTask(sURLList[2], path, sNameList[2]);
        });
        bottomLeftView->setName(sNameList[2]);
        bottomLeftView->setAnchorPoint(Vec2(1, 1));
        bottomLeftView->setPosition(VisibleRect::center());
        this->addChild(bottomLeftView);

        Node* bottomRightView = createDownloadView(sNameList[3], [this](Object*) {
            auto view = this->getChildByName(sNameList[3]);
            auto btn  = (ui::Button*)view->getChildByTag(TAG_BUTTON);
            btn->setEnabled(false);
            btn->setVisible(false);
            auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
            bar->setPercent(0);
            bar->setVisible(true);
            bar->setEnabled(true);
            auto path = FileUtils::getInstance()->getWritablePath() + "CppTests/DownloaderTest/" + sNameList[3];
            auto task =
                this->downloader->createDownloadFileTask(sURLList[3], path, sNameList[3], sBigFileDigest, false);
        });
        bottomRightView->setName(sNameList[3]);
        bottomRightView->setAnchorPoint(Vec2(0, 1));
        bottomRightView->setPosition(VisibleRect::center());
        this->addChild(bottomRightView);

        // define progress callback
        downloader->onTaskProgress = [this](const network::DownloadTask& task) {
            Node* view    = this->getChildByName(task.identifier);
            auto bar      = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
            float percent = float(task.progressInfo.totalBytesReceived * 100) / task.progressInfo.totalBytesExpected;
            bar->setPercent(percent);
            char buf[128];
            fmt::format_to_z(buf, "{:.1f}%[total {} KB]", percent, int(task.progressInfo.totalBytesExpected / 1024));

            auto status = (Label*)view->getChildByTag(TAG_STATUS);
            status->setString(buf);

            auto ret = format_byte_per_sec(task.progressInfo.speedInBytes, buf, 128);
            *ret.out = '\0';
            AXLOGI("[{}%] speed: {}/s", percent, buf);
        };

        // define success callback
        downloader->onDataTaskSuccess = [this](const ax::network::DownloadTask& task,
                                               std::vector<unsigned char>& data) {
            // create texture from data
            Texture2D* texture = nullptr;
            do
            {
                Image img;
                if (false == img.initWithImageData(data.data(), data.size(), false))
                {
                    break;
                }

                texture = new Texture2D();
                if (false == texture->initWithImage(&img))
                {
                    break;
                }
                auto sprite   = Sprite::createWithTexture(texture);
                auto view     = this->getChildByName(task.identifier);
                auto viewSize = view->getContentSize();
                sprite->setPosition(viewSize.width / 2, viewSize.height / 2);
                auto spriteSize = sprite->getContentSize();
                float scale = MIN((viewSize.height - 20) / spriteSize.height, (viewSize.width - 20) / spriteSize.width);
                sprite->setScale(scale);
                view->addChild(sprite, 5, TAG_SPRITE);

                auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
                btn->setEnabled(true);
                btn->setVisible(true);
                auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
                bar->setVisible(false);
            } while (0);
            AX_SAFE_RELEASE(texture);
        };

        downloader->onFileTaskSuccess = [this](const ax::network::DownloadTask& task) {
            Texture2D* texture = nullptr;
            do
            {
                auto view = this->getChildByName(task.identifier);
                if (task.storagePath.find(".png") != std::string::npos)
                {
                    // create sprite from file
                    auto sprite   = Sprite::create(task.storagePath);
                    auto viewSize = view->getContentSize();
                    sprite->setPosition(viewSize.width / 2, viewSize.height / 2);
                    auto spriteSize = sprite->getContentSize();
                    float scale =
                        MIN((viewSize.height - 20) / spriteSize.height, (viewSize.width - 20) / spriteSize.width);
                    sprite->setScale(scale);
                    view->addChild(sprite, 5, TAG_SPRITE);
                    AX_SAFE_RELEASE(texture);
                }
                else
                {
                    // download big file success
                    auto msg    = fmt::format("Download [{}] success.", task.identifier);
                    auto status = (Label*)view->getChildByTag(TAG_STATUS);
                    status->setString(msg);
                }
                auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
                btn->setEnabled(true);
                btn->setVisible(true);
                auto bar = (ui::LoadingBar*)view->getChildByTag(TAG_PROGRESS_BAR);
                bar->setVisible(false);
            } while (0);
        };

        // define failed callback
        downloader->onTaskError = [this](const ax::network::DownloadTask& task, int errorCode, int errorCodeInternal,
                                         std::string_view errorStr) {
            AXLOGW("Failed to download : {}, identifier({}) error code({}), internal error code({}) desc({})",
                   task.requestURL, task.identifier, errorCode, errorCodeInternal, errorStr);
            auto view   = this->getChildByName(task.identifier);
            auto status = (Label*)view->getChildByTag(TAG_STATUS);
            status->setString(errorStr.length() ? errorStr : "Download failed.");

            auto btn = (ui::Button*)view->getChildByTag(TAG_BUTTON);
            btn->setEnabled(true);
            btn->setVisible(true);
        };
    }
};

struct DownloaderMultiTask : public TestCase
{
    CREATE_FUNC(DownloaderMultiTask);

    virtual std::string title() const override { return "Downloader Multi Task"; }
    virtual std::string subtitle() const override { return "see the console output"; }

    std::unique_ptr<network::Downloader> downloader;

    DownloaderMultiTask()
    {
        // countOfMaxProcessingTasks 32
        network::DownloaderHints hints = {32, 60, ".going"};
        downloader.reset(new network::Downloader(hints));
    }

    virtual void onEnter() override
    {
        TestCase::onEnter();
        char path[256];
        char name[64];
        // add 64 download task at same time.
        for (int i = 0; i < 64; i++)
        {
            auto namesv = fmt::format_to_z(name, "{}_{}", i, sNameList[0]);
            auto pathsv = fmt::format_to_z(path, "{}CppTests/DownloaderTest/{}",
                                           FileUtils::getInstance()->getWritablePath().c_str(), name);
            AXLOGI("downloader task create: {}", name);
            this->downloader->createDownloadFileTask(sURLList[0], pathsv, namesv);
        }

        downloader->onFileTaskSuccess =
            ([](const network::DownloadTask& task) { AXLOGI("downloader task success: {}", task.identifier); });

        downloader->onTaskError =
            ([](const network::DownloadTask& task, int errorCode, int errorCodeInternal, std::string_view errorStr) {
            AXLOGI("downloader task failed : {}, identifier({}) error code({}), internal error code({}) desc({})",
                   task.requestURL, task.identifier, errorCode, errorCodeInternal, errorStr);
        });
    }
};

#if !defined(__EMSCRIPTEN__)
struct DownloaderCancelTest : public TestCase
{
    CREATE_FUNC(DownloaderCancelTest);

    virtual std::string title() const override { return "Downloader Cancel Test"; }
    virtual std::string subtitle() const override
    {
        return "cancel(): keep partial files; cancel(true) or cleanup(): remove them";
    }

    std::unique_ptr<network::Downloader> downloader;
    std::shared_ptr<network::DownloadTask> task;
    std::string storagePath;
    int64_t expectedBytes = 0;  // Reuse the last known size when restarting the same download.
    bool cleanupRequested = false;
    bool cancelRequested  = false;
    bool hadTempFiles     = false;
    Label* status         = nullptr;
    ui::Button* startBtn   = nullptr;
    ui::Button* cancelBtn  = nullptr;
    ui::Button* cleanBtn   = nullptr;
    ui::Button* cleanupBtn = nullptr;

    DownloaderCancelTest() { downloader.reset(new network::Downloader()); }

    template <class Callback>
    ui::Button* createButton(const char* text, const Vec2& pos, Callback callback)
    {
        auto btn = ui::Button::create("cocosui/animationbuttonnormal.png", "cocosui/animationbuttonpressed.png");
        btn->setTitleText(text);
        btn->setPosition(pos);
        btn->addClickEventListener([callback](auto*) { callback(); });
        this->addChild(btn);
        return btn;
    }

    void setRunning(bool running)
    {
        startBtn->setEnabled(!running);
        cancelBtn->setEnabled(running);
        cleanBtn->setEnabled(running);
        cleanupBtn->setEnabled(false);
    }

    int64_t partialFileSize() const
    {
        auto bytes = FileUtils::getInstance()->getFileSize(storagePath + ".tmp");
        return bytes > 0 ? bytes : 0;
    }

    std::string formatProgress(int64_t receivedBytes) const
    {
        constexpr double bytesPerMiB = 1024.0 * 1024.0;
        if (expectedBytes <= 0)
            return fmt::format("{:.2f} MiB / unknown", receivedBytes / bytesPerMiB);

        return fmt::format("{:.2f} / {:.2f} MiB ({:.1f}%)", receivedBytes / bytesPerMiB, expectedBytes / bytesPerMiB,
                           100.0 * receivedBytes / expectedBytes);
    }

    void requestCancel(bool cleanup)
    {
        if (!task)
            return;
        cancelRequested  = true;
        cleanupRequested = cleanup;
        auto fu          = FileUtils::getInstance();
        hadTempFiles     = fu->isFileExist(storagePath + ".tmp") && fu->isFileExist(storagePath + ".tmp.digest");
        status->setString(cleanup ? "cancel(true) requested, waiting for onTaskCancelled..."
                                  : "cancel() requested, waiting for onTaskCancelled...");
        task->cancel(cleanup);
        if (cleanup)
            task->cancel();  // A plain cancel must not undo the cleanup request.
    }

    virtual void onEnter() override
    {
        TestCase::onEnter();

        auto center = VisibleRect::center();
        storagePath = FileUtils::getInstance()->getWritablePath() + "CppTests/DownloaderTest/cancel_test.zip";

        status = Label::createWithTTF("Press Start, then one of the cancel buttons", "fonts/arial.ttf", 16);
        status->setPosition(center.x, center.y + 80);
        status->setDimensions(VisibleRect::getVisibleRect().size.width - 40, 100);
        status->setAlignment(TextHAlignment::CENTER, TextVAlignment::CENTER);
        this->addChild(status);

        startBtn = createButton("Start", Vec2(center.x - 200, center.y - 20), [this] {
            cancelRequested = cleanupRequested = false;
            setRunning(true);
            status->setString(fmt::format("Starting from: {}", formatProgress(partialFileSize())));
            task = downloader->createDownloadFileTask(sURLList[3], storagePath, "cancel_test", sBigFileDigest);
            if (!task)
            {
                status->setString("FAIL: could not start download");
                setRunning(false);
            }
        });
        cancelBtn = createButton("cancel()", Vec2(center.x, center.y - 20), [this] { requestCancel(false); });
        cleanBtn = createButton("cancel(true)", Vec2(center.x + 200, center.y - 20), [this] { requestCancel(true); });
        cleanupBtn = createButton("cleanup()", Vec2(center.x, center.y - 75), [this] {
            auto fu   = FileUtils::getInstance();
            bool pass = downloader->cleanup(*task) && !fu->isFileExist(storagePath + ".tmp") &&
                        !fu->isFileExist(storagePath + ".tmp.digest");
            auto message = pass ? "PASS: cleanup() removed both temp files"
                                : "FAIL: cleanup() did not remove both temp files";
            status->setString(fmt::format("{}\nPartial on disk: {}", message, formatProgress(partialFileSize())));
            cleanupBtn->setEnabled(false);
        });
        setRunning(false);

        downloader->onTaskProgress = [this](const network::DownloadTask& t) {
            if (t.progressInfo.totalBytesExpected > 0)
                expectedBytes = t.progressInfo.totalBytesExpected;
            if (!cancelRequested)
                status->setString(fmt::format("Downloading: {}", formatProgress(t.progressInfo.totalBytesReceived)));
        };

        downloader->onFileTaskSuccess = [this](const network::DownloadTask&) {
            status->setString("Download finished before it was cancelled, press Start to try again.");
            setRunning(false);
        };

        downloader->onTaskError = [this](const network::DownloadTask&, int errorCode, int, std::string_view errorStr) {
            status->setString(fmt::format("FAIL: onTaskError({}) {} instead of onTaskCancelled", errorCode, errorStr));
            setRunning(false);
        };

        downloader->onTaskCancelled = [this](const network::DownloadTask& t) {
            auto fu           = FileUtils::getInstance();
            bool tmpExists    = fu->isFileExist(t.storagePath + ".tmp");
            bool digestExists = fu->isFileExist(t.storagePath + ".tmp.digest");
            // A task cancelled before it starts need not have created any temp files.
            bool pass = cancelRequested && tmpExists == digestExists &&
                        (cleanupRequested ? !tmpExists : !hadTempFiles || tmpExists);

            auto msg = fmt::format("{}: onTaskCancelled after cancel({}), .tmp {}, .tmp.digest {}",
                                   pass ? "PASS" : "FAIL", cleanupRequested ? "true" : "", tmpExists ? "exists" : "gone",
                                   digestExists ? "exists" : "gone");
            AXLOGI("{}", msg);
            status->setString(fmt::format("{}\nPartial on disk: {}", msg, formatProgress(partialFileSize())));
            setRunning(false);
            cleanupBtn->setEnabled(!cleanupRequested && (tmpExists || digestExists));
        };
    }
};
#endif

DownloaderTests::DownloaderTests()
{
    ADD_TEST_CASE(DownloaderTest);
    ADD_TEST_CASE(DownloaderMultiTask);
#if !defined(__EMSCRIPTEN__)
    ADD_TEST_CASE(DownloaderCancelTest);
#endif
};

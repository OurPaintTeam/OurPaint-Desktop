#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <random>
#include <string>

#include "Document.h"
#include "UIController.h"
#include <cstdlib>
#include <optional>

namespace app {
namespace {
namespace fs = std::filesystem;

class UIControllerDocuments : public testing::Test {
    protected:
        void SetUp() override {
            std::random_device random;
            for (int i = 0; i < 16; ++i) {
                const auto candidate = fs::temp_directory_path() /
                    ("ourpaint-documents-" + std::to_string(random()));
                std::error_code error;
                if (fs::create_directory(candidate, error)) {
                    root = candidate;
                    break;
                }
                ASSERT_FALSE(error) << error.message();
            }
            ASSERT_FALSE(root.empty());

            if (const char* value = std::getenv(configVariable)) {
                previousConfig_ = value;
            }

            const auto temporaryConfig = root.string();
            ASSERT_EQ(setConfig(temporaryConfig.c_str()), 0);
            configChanged_ = true;
        }

        void TearDown() override {
            if (configChanged_) {
                EXPECT_EQ(setConfig(previousConfig_ ? previousConfig_->c_str() : nullptr), 0);
            }
            if (!root.empty()) {
                std::error_code error;
                fs::remove_all(root, error);
            }
        }

        fs::path root;

    private:
#ifdef _WIN32
        static constexpr const char* configVariable = "APPDATA";
#else
        static constexpr const char* configVariable = "XDG_CONFIG_HOME";
#endif

        static int setConfig(const char* value) {
#ifdef _WIN32
            return _putenv_s(configVariable, value ? value : "");
#else
            return value ? setenv(configVariable, value, 1) : unsetenv(configVariable);
#endif
        }

        std::optional<std::string> previousConfig_;
        bool configChanged_ = false;
};

TEST_F(UIControllerDocuments, DraftIsOnlyInMemoryAndLastViewDoesNotOwnTheDocument) {
    UIController ui;

    const auto metadata = app::ApplicationPaths::recentDocumentsFilePath();
    EXPECT_FALSE(fs::exists(metadata));
    const auto document = ui.createDocument("Untitled");
    const auto first = ui.createDocumentView(document);
    const auto second = ui.createDocumentView(document);
    EXPECT_FALSE(ui.documentModified(document));
    EXPECT_TRUE(ui.documentPath(document).empty());
    EXPECT_TRUE(ui.recentDocuments().empty());
    EXPECT_FALSE(fs::exists(root / ".ourpaint"));
    ui.closeDocumentView(first);
    EXPECT_NE(ui.findViewport(second), nullptr);
    ui.closeDocumentView(second);
    EXPECT_EQ(ui.documentName(document), "Untitled");
    EXPECT_TRUE(ui.closeDocument(document));
    EXPECT_TRUE(ui.documents().empty());
    EXPECT_TRUE(fs::is_empty(root));
}

TEST_F(UIControllerDocuments, SaveAndReopenPreserveIdentityAndFailedSavePreservesDestination) {
    UIController ui;
    const auto document = ui.createDocument("Untitled");

    const auto draftRename = ui.renameDocument(document, "Plate");
    ASSERT_TRUE(draftRename);
    ASSERT_TRUE(draftRename.value());
    EXPECT_FALSE(ui.documentModified(document));

    const auto first = root / "first.ourp";
    ASSERT_TRUE(ui.saveDocumentAs(document, first));

    const auto reopened = ui.openDocument(root / "." / "first.ourp");
    ASSERT_TRUE(reopened);
    EXPECT_EQ(reopened.value(), document);
    EXPECT_EQ(ui.documents().size(), 1U);

    const auto rename = ui.renameDocument(document, "Changed");
    ASSERT_TRUE(rename);
    ASSERT_TRUE(rename.value());

    const auto current = root / "Changed.ourp";
    EXPECT_FALSE(fs::exists(first));
    ASSERT_TRUE(fs::is_regular_file(current));
    EXPECT_FALSE(ui.documentModified(document));

    const auto occupied = root / "occupied.ourp";
    ASSERT_TRUE(static_cast<bool>(std::ofstream(occupied) << "keep me"));
    EXPECT_FALSE(ui.saveDocumentAs(document, occupied));
    EXPECT_EQ(ui.documentPath(document), fs::weakly_canonical(current));

    std::ifstream stream(occupied);
    ASSERT_TRUE(stream);
    const std::string contents((std::istreambuf_iterator<char>(stream)), {});
    EXPECT_EQ(contents, "keep me");

    UIController reader;
    const auto loaded = reader.openDocument(current);
    ASSERT_TRUE(loaded);
    EXPECT_EQ(reader.documentName(loaded.value()), "Changed");
    EXPECT_FALSE(reader.documentModified(loaded.value()));

    EXPECT_TRUE(ui.saveDocument(document));
    EXPECT_FALSE(fs::exists(first));
    EXPECT_FALSE(ui.documentModified(document));
}

TEST_F(UIControllerDocuments, SavingAnOpenedDocumentPreservesGeometryAndIndependentViews) {
    core::Document source("Geometry");
    ASSERT_TRUE(source.sketch().addPoint({2.0, 3.0}));
    ASSERT_TRUE(source.sketch().addLine({0.0, 0.0}, {4.0, 0.0}));
    const auto encoded = core::persistence::encodeDocument(source);
    ASSERT_TRUE(encoded);
    const auto original = root / "original.ourp";
    {
        std::ofstream stream(original, std::ios::binary);
        stream.write(reinterpret_cast<const char*>(encoded.value().data()), std::streamsize(encoded.value().size()));
        ASSERT_TRUE(stream);
    }
    UIController ui;
    const auto opened = ui.openDocument(original);
    ASSERT_TRUE(opened);
    const auto first = ui.createDocumentView(opened.value());
    const auto second = ui.createDocumentView(opened.value());
    auto* viewport = ui.findViewport(second);
    const auto copy = root / "copy.ourp";
    ASSERT_TRUE(ui.saveDocumentAs(opened.value(), copy));
    EXPECT_EQ(ui.findViewport(second), viewport);
    ui.closeDocumentView(first);
    EXPECT_EQ(ui.documentOf(second), opened.value());
    std::ifstream stream(copy, std::ios::binary);
    const core::persistence::DocumentBytes bytes((std::istreambuf_iterator<char>(stream)), {});
    EXPECT_EQ(bytes, encoded.value());
    EXPECT_TRUE(fs::exists(original));
}

TEST_F(UIControllerDocuments, InvalidInputAndDestinationCollisionLeaveOpenViewsIntact) {
    UIController ui;
    const auto document = ui.createDocument("A");
    const auto view = ui.createDocumentView(document);
    auto* viewport = ui.findViewport(view);
    const auto file = root / "a.ourp";
    ASSERT_TRUE(ui.saveDocumentAs(document, file));
    const auto other = ui.createDocument("B");
    EXPECT_FALSE(ui.saveDocumentAs(other, file));
    EXPECT_TRUE(ui.documentPath(other).empty());
    const auto corrupt = root / "corrupt.ourp";
    std::ofstream(corrupt, std::ios::binary) << "not a document";
    EXPECT_FALSE(ui.openDocument(corrupt));
    EXPECT_FALSE(ui.openDocument(root / "missing.ourp"));
    EXPECT_EQ(ui.documents().size(), 2U);
    EXPECT_EQ(ui.findViewport(view), viewport);
    EXPECT_TRUE(ui.closeDocument(document));
    EXPECT_EQ(ui.findViewport(view), nullptr);
    EXPECT_NE(ui.createDocument("C"), document);
}

TEST_F(UIControllerDocuments, MetadataContainsRecentPathsAndNoUnsavedDraft) {
    const auto metadata = ApplicationPaths::recentDocumentsFilePath();
    const auto file = root / "drawing.ourp";
    {
        UIController ui;
        ASSERT_FALSE(ui.start());
        ui.createDocument("Private unsaved draft");

        const auto document = ui.createDocument("Drawing");
        ASSERT_TRUE(ui.saveDocumentAs(document, file));
        ASSERT_TRUE(ui.saveDocument(document));
        ASSERT_FALSE(ui.metadataError());
        ASSERT_EQ(ui.recentDocuments().size(), 1U);
    }

    UIController restored;
    ASSERT_FALSE(restored.start());
    ASSERT_EQ(restored.recentDocuments().size(), 1U);
    EXPECT_EQ(restored.recentDocuments().front(), fs::weakly_canonical(file));
    EXPECT_TRUE(restored.documents().empty());

    std::ifstream stream(metadata);
    ASSERT_TRUE(stream);
    const std::string text((std::istreambuf_iterator<char>(stream)), {});
    EXPECT_EQ(text.find("Private unsaved draft"), std::string::npos);
}

TEST_F(UIControllerDocuments, BrokenMetadataIsNotOverwrittenAndDoesNotFailDocumentSave) {
    const auto metadata = ApplicationPaths::recentDocumentsFilePath();
    ASSERT_FALSE(metadata.empty());

    const auto relative = metadata.lexically_relative(root);
    ASSERT_FALSE(relative.empty());
    ASSERT_NE(relative, fs::path("."));
    ASSERT_NE(*relative.begin(), fs::path(".."));

    fs::create_directories(metadata.parent_path());

    const std::string original = "future or corrupt metadata";
    ASSERT_TRUE(static_cast<bool>(std::ofstream(metadata) << original));

    UIController ui;
    ASSERT_TRUE(ui.start());

    const auto document = ui.createDocument("Drawing");
    const auto drawing = root / "drawing.ourp";
    ASSERT_TRUE(ui.saveDocumentAs(document, drawing));
    EXPECT_TRUE(fs::is_regular_file(drawing));
    EXPECT_FALSE(ui.documentModified(document));
    EXPECT_TRUE(ui.metadataError());

    std::ifstream stream(metadata);
    ASSERT_TRUE(stream);
    const std::string contents((std::istreambuf_iterator<char>(stream)), {});
    EXPECT_EQ(contents, original);
}

TEST_F(UIControllerDocuments, MetadataWriteFailureDoesNotFailDocumentSave) {
    const auto metadata = ApplicationPaths::recentDocumentsFilePath();
    const auto blocked = metadata.parent_path();

    const auto relative = blocked.lexically_relative(root);
    ASSERT_FALSE(relative.empty());
    ASSERT_NE(*relative.begin(), fs::path(".."));
    ASSERT_NE(relative, fs::path("."));

    UIController ui;
    ASSERT_FALSE(ui.start());

    fs::create_directories(blocked.parent_path());
    ASSERT_TRUE(static_cast<bool>(
        std::ofstream(blocked) << "This is a file, not a directory"));

    const auto document = ui.createDocument("Drawing");
    const auto drawing = root / "drawing.ourp";
    ASSERT_TRUE(ui.saveDocumentAs(document, drawing));
    EXPECT_TRUE(fs::is_regular_file(drawing));
    EXPECT_FALSE(ui.documentModified(document));
    ASSERT_TRUE(ui.metadataError());
    EXPECT_EQ(ui.metadataError()->stage, FileStage::CreateDirectory);
}
}  // namespace
}  // namespace app

#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include <QFile>
#include <QTemporaryDir>

#include "HideLooseAssetService.h"
#include "SettingsService.h"
#include "MockSettingsService.h"

using namespace BsaPacker;
using ::testing::NaggyMock;
using ::testing::Return;

namespace BsaPackerTests
{
	class HideLooseAssetServiceFacts : public ::testing::Test
	{
	protected:
		void SetUp() override {
			naggyMockSettingsService = new NaggyMock<MockSettingsService>();
		}

		void TearDown() override {
			delete naggyMockSettingsService;
		}

		NaggyMock<MockSettingsService>* naggyMockSettingsService;
	};

	TEST_F(HideLooseAssetServiceFacts, Ctor_Always_Constructs)
	{
		EXPECT_NO_THROW(
			auto result = HideLooseAssetService(
				naggyMockSettingsService);
		);
	}

	TEST_F(HideLooseAssetServiceFacts, HideLooseAssets_EmptyItemsInBlacklist_HidesTheOtherFiles)
	{
		for (const char* list : { ".txt;", "", " .TXT " }) {
			ON_CALL(*naggyMockSettingsService, GetPluginSetting(SettingsService::SETTING_HIDE_LOOSE_ASSETS))
				.WillByDefault(Return(QVariant(true)));
			ON_CALL(*naggyMockSettingsService, GetPluginSetting(SettingsService::SETTING_BLACKLISTED_FILES))
				.WillByDefault(Return(QVariant(QString(list))));
			QTemporaryDir mod;
			const QDir dir(mod.path());
			ASSERT_TRUE(dir.mkpath("textures"));
			for (const char* name : { "textures/a.dds", "textures/a.txt" }) {
				QFile file(dir.filePath(name));
				ASSERT_TRUE(file.open(QIODevice::WriteOnly));
			}

			ASSERT_TRUE(HideLooseAssetService(naggyMockSettingsService).HideLooseAssets(dir));

			EXPECT_FALSE(dir.exists("textures/a.dds")) << list;
			EXPECT_TRUE(dir.exists("textures.mohidden/a.dds")) << list;
			EXPECT_EQ(dir.exists("textures/a.txt"), QString(list).contains("txt", Qt::CaseInsensitive)) << list;
		}
	}
}

#include "gtest/gtest.h"
#include "gmock/gmock.h"

#include <bsapacker/ArchiveBuilderHelper.h>
#include "SettingsService.h"
#include "MockSettingsService.h"

using namespace BsaPacker;
using std::filesystem::path;
using ::testing::NaggyMock;
using ::testing::Return;

namespace BsaPackerTests
{
	class ArchiveBuilderHelperFacts : public ::testing::Test
	{
	protected:
		void SetUp() override {
			naggyMockSettingsService = new NaggyMock<MockSettingsService>();
			naggyPath = new NaggyMock<path>();
		}

		void TearDown() override {
			delete naggyMockSettingsService;
			delete naggyPath;
		}

		NaggyMock<MockSettingsService>* naggyMockSettingsService;
		NaggyMock<std::filesystem::path>* naggyPath;
	};

	TEST_F(ArchiveBuilderHelperFacts, Ctor_Always_Constructs)
	{
		EXPECT_NO_THROW(
			auto result = ArchiveBuilderHelper(naggyMockSettingsService);
		);
	}

	TEST_F(ArchiveBuilderHelperFacts, isExtensionBlacklisted_DefaultList_IsSplitOnSemicolons)
	{
		ON_CALL(*naggyMockSettingsService, GetPluginSetting(SettingsService::SETTING_BLACKLISTED_FILES))
			.WillByDefault(Return(QVariant(".txt;.hkx;.xml;.ini;.bk2")));
		const ArchiveBuilderHelper helper(naggyMockSettingsService);

		EXPECT_TRUE(helper.isExtensionBlacklisted("docs/readme.txt"));
		EXPECT_TRUE(helper.isExtensionBlacklisted("video/Intro.BK2"));
		EXPECT_FALSE(helper.isExtensionBlacklisted("textures/a.dds"));
		EXPECT_FALSE(helper.isExtensionBlacklisted("docs/LICENSE"));
	}

	TEST_F(ArchiveBuilderHelperFacts, isExtensionBlacklisted_ListOfTheUser_SpacesAndEmptyItemsAreIgnored)
	{
		ON_CALL(*naggyMockSettingsService, GetPluginSetting(SettingsService::SETTING_BLACKLISTED_FILES))
			.WillByDefault(Return(QVariant(" .TXT ; .ini .xml;;")));
		const ArchiveBuilderHelper helper(naggyMockSettingsService);

		EXPECT_TRUE(helper.isExtensionBlacklisted("a.txt"));
		EXPECT_TRUE(helper.isExtensionBlacklisted("a.ini"));
		EXPECT_TRUE(helper.isExtensionBlacklisted("a.xml"));
		EXPECT_FALSE(helper.isExtensionBlacklisted("LICENSE"));
	}
}

// Tries the iOS app's code for mods without a device; mods_test.py builds and runs it, and makes the mods.
//
// mods_test <folder of the game> <address of the site> [<name of a mod> <its size> <its MD5> ...]
#include "files/mod_places.h"
#include "foundation.h"
#include "menu/words.h"
#include "mods/mods.h"
#include "mods/plain_text.h"
#include "mods/record.h"
#include <cstdarg>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>

using mods::Choice;
using mods::Mods;

namespace
{
	int s_wrong;

	void Check(const std::string& what, const std::string& found, const std::string& wanted)
	{
		if (found != wanted)
		{
			++s_wrong;
			printf("WRONG %s\n  found:  %s\n  wanted: %s\n", what.c_str(), found.c_str(), wanted.c_str());
		}
	}

	std::string Together(const std::vector<std::string>& texts)
	{
		std::string all;
		for (const std::string& text : texts)
		{
			all += (all.empty() ? "" : "|") + text;
		}
		return all;
	}

	void CheckPlaces()
	{
		const std::map<std::string, std::string> wanted = {{"Data/Characters/Miku/Miku.cpu.spc", "characters/miku/miku.cpu.spc"},
			{"My mod\\UI\\frontend\\a.stz ", "ui/frontend/a.stz"},
			{"x/Miku/Miku.gpu.spc", "characters/miku/miku.gpu.spc|localcharacters/miku/miku.gpu.spc"},
			{"Miku_FE/miku_fe.cpu.spc", "fecharacters/miku_fe/miku_fe.cpu.spc"}, {"Miku/other.cpu.spc", ""}, {"readme.txt", ""},
			{"ui", ""}, {"mod/ui/", ""}, {"ui/../../save.bin", ""}, {"", ""},
			{"Mod/Movies/Intro.USM", "movies/intro.usm"}, {"movies/intro.mp4", ""}, {"movies/more/intro.usm", ""},
			{"sound/a.pck", "sound/a.pck"}, {"sound/a.bnk", ""}, {"212480\\remote\\AST_Save.bin", "save/ast_save.bin"},
			{"x/ReShade.ini", "look/reshade.ini"}, {"x/My Preset 2.ini", "look/my preset 2.ini"}, {"x/other.ini", ""}};
		for (const auto& [path, places] : wanted)
		{
			Check("place of " + path, Together(files::PlacesOfModFile(path)), places);
		}
		Check("versions", Together(files::VersionsOfMod({"B/Data/ui/a", "A/Data/ui/a", "C/ui/b"})), "A/Data/|B/Data/|C/");
		Check("with what is in no folder", Together(files::VersionsOfMod({"B/ui/a", "A/ui/a", "ast_save.bin"})), "A/|B/");
		Check("of which one is in no folder", std::to_string(files::VersionsOfMod({"ast_save.bin", "ui/a", "A/ui/a"}).size()), "2");
		Check("no versions", Together(files::VersionsOfMod({"B/Data/ui/a", "A/Data/ui/b"})), "");
		Check("partly for Windows", files::CanUseMod({"ui/a", "bin/Tool.DLL"}) ? "yes" : "no", "yes");
		Check("a part for Windows", files::HasWindowsPart({"ui/a", "bin/Tool.DLL"}) ? "yes" : "no", "yes");
		Check("only for Windows", files::CanUseMod({"readme.txt", "bin/Tool.DLL"}) ? "yes" : "no", "no");
		Check("useful", files::CanUseMod({"readme.txt", "ui/a"}) ? "yes" : "no", "yes");
	}

	void CheckTexts()
	{
		Check("a page", mods::PlainText("<p>One &amp; two</p>\n<p>It&#39;s <b>three</b>.<br>four</p><ul><li>a</li><li>b</li></ul>"),
			"One & two\nIt's three.\nfour\na\nb");
		Check("empty lines", mods::PlainText("a<br><br><br><br>b &nbsp; "), "a\n\nb");
		Check("not a tag", mods::PlainText("1 < 2 & 3 &unknown; <!-- no --><script>x()</script>ok"), "1 < 2 & 3 &unknown; ok");
		Check("a cry", mods::FirstSentence("Hello! Import the folder. Then play."), "Hello! Import the folder.");
		Check("an initial", mods::FirstSentence("This is Philip J. Fry in the game. Yes."), "This is Philip J. Fry in the game.");
		Check("without an end", mods::FirstSentence("It has<br>been done"), "It has been done");
	}

	mods::ModPointer MakeMod(int id)
	{
		return mods::ModOf(@{@"_idRow" : @(id), @"_sName" : @" Mod ", @"_aSubmitter" : @{@"_sName" : @"Me"}});
	}

	void Wait(const Mods& all)
	{
		while (all.Fetching())
		{
			CFRunLoopRunInMode(kCFRunLoopDefaultMode, .05, false);
		}
	}

	std::string FilesOf(const std::string& folder)
	{
		std::vector<std::string> found;
		std::error_code error;
		for (const auto& entry : std::filesystem::recursive_directory_iterator(folder, error))
		{
			if (entry.is_regular_file())
			{
				found.push_back(entry.path().string().substr(folder.size() + 1));
			}
		}
		std::sort(found.begin(), found.end());
		return Together(found);
	}

	std::string ReadStart(const std::string& path)
	{
		std::ifstream file(path);
		std::string text(16, ' ');
		file.read(text.data(), 16);
		return text;
	}

	void CheckFetching(const std::string& game, std::map<std::string, Choice>& site)
	{
		const auto all = std::make_shared<Mods>(game, game + "/own");
		int added = 0;
		all->Tell([] {}, [&](mods::ModPointer) { ++added; });
		const auto fetch = [&](int id, const Choice& choice)
		{
			all->Fetch(MakeMod(id), choice);
			Wait(*all);
			return all->problem.empty() ? FilesOf(game + "/mods/gb" + std::to_string(id)) : all->problem;
		};
		const auto fetchWhileBusy = [&](int id, const Choice& choice) // the main thread hears of it when all is done already
		{
			all->Fetch(MakeMod(id), choice);
			sleep(1);
			Wait(*all);
			return all->problem;
		};
		Check("while the app is busy", fetchWhileBusy(1, site["character.zip"]), "");
		Check("a character", fetch(1, site["character.zip"]),
			"characters/miku/miku.cpu.spc|characters/miku/miku.gpu.spc|fecharacters/miku_fe/miku_fe.cpu.spc|"
			"localcharacters/miku/miku.cpu.spc|localcharacters/miku/miku.gpu.spc");
		Check("7z", fetch(2, site["folders.7z"]), "gamedata/racers.zat|ui/frontend/a/b.stz");
		Choice blue = site["versions.zip"];
		blue.version = "Blue + White/Data/";
		Check("one version", fetch(3, blue), "ui/car.stz");
		Check("the right version", ReadStart(game + "/mods/gb3/ui/car.stz"), "Blue + White/Dat");
		Check("added", std::to_string(added), "4");

		const std::string own = game + "/own/save_gb10";
		Check("movies and sound", fetch(9, site["more.zip"]), "movies/intro.usm|sound/b.pck");
		Check("a saved game", fetch(10, site["save.zip"]), "save/ast_save.bin");
		Check("which has one", mods::FolderWithSave(game, "gb9/gb10/gb1") + mods::FolderWithSave(game, "gb9/gb1"), "gb10");
		Check("a bad saved game", fetch(11, site["bad_save.zip"]), "That did not work: the file is damaged");
		Check("a look", fetch(12, site["look.zip"]) + " " + ReadStart(game + "/mods/gb12/look.ini"), "look.ini Cold Preset.iniC");
		Choice mii = site["apart.zip"], racers;
		mii.character = "mii";
		racers.racers = 4;
		Check("one of two characters", fetch(13, mii), "characters/mii/mii.cpu.spc");
		Check("a number of racers", fetch(14, racers) + " " + ReadStart(game + "/mods/gb14/racers.txt").substr(0, 2), "racers.txt 4 ");
		std::filesystem::create_directories(own);
		for (int id = 9; id <= 14; ++id)
		{
			if (all->library.Has(*MakeMod(id)))
			{
				all->library.Delete(*MakeMod(id));
			}
		}
		Check("what was reached with it goes too", std::filesystem::exists(own) ? "still there" : "", "");
		added = 3;

		const std::string address = site["character.zip"].url, its = address.substr(0, address.rfind('/') + 1);
		Choice broken = site["character.zip"];
		broken.url = its + "breaks/character.zip";
		Check("a connection that breaks", fetch(6, broken).substr(0, 27), "characters/miku/miku.cpu.sp");
		broken.url = its + "again/character.zip";
		Check("a site that starts again", fetch(7, broken).substr(0, 27), "characters/miku/miku.cpu.sp");
		all->library.Delete(*MakeMod(6));
		all->library.Delete(*MakeMod(7));
		broken.url = "http://127.0.0.1:1/character.zip";
		Check("no site", fetch(4, broken), "That did not work: GameBanana cannot be reached. Is your device connected to the internet?");

		Choice damaged = site["character.zip"], missing = damaged;
		damaged.md5[0] = damaged.md5[0] == '0' ? '1' : '0';
		missing.url += ".not";
		const std::string failed = "That did not work: ";
		Check("another sum", fetch(4, damaged), failed + "the file is damaged");
		Check("not there", fetch(4, missing), failed + "HTTP 404");
		Check("for Windows", fetch(4, site["windows.zip"]), "ui/car.stz");
		all->library.Delete(*MakeMod(4));
		Check("nothing in it", fetch(4, site["nothing.zip"]), failed + "there is nothing in it for the game");
		Check("the one that was there stays", fetch(1, damaged) + FilesOf(game + "/mods/gb1").substr(0, 28),
			failed + "the file is damagedcharacters/miku/miku.cpu.spc");
		Check("nothing left behind", std::filesystem::exists(game + "/mods/gb4.part") ? "a part" : "", "");

		all->Fetch(MakeMod(5), site["character.zip"]);
		all->Stop();
		Wait(*all);
		Check("stopped", all->problem + FilesOf(game + "/mods/gb5"), "");
		Check("not added", std::to_string(added), "6");
	}

	void CheckLibrary(const std::string& game)
	{
		mods::ModLibrary library(game, game + "/own");
		const auto one = MakeMod(1), two = MakeMod(2), three = MakeMod(3);
		Check("kept", library.Environment(), " SASRT_MODS=gb1/gb2/gb3");
		library.Turn(*one, false);
		library.Turn(*two, false);
		library.Turn(*one, true);
		Check("the last one last", library.Environment(), " SASRT_MODS=gb3/gb1");
		Check("kept once more", mods::ModLibrary(game, game + "/own").Environment(), " SASRT_MODS=gb3/gb1");
		Check("no rival", library.RivalOf(*one) ? "one" : "", "");
		std::filesystem::copy(game + "/mods/gb3/ui", game + "/mods/gb1/ui", std::filesystem::copy_options::recursive);
		Check("a rival", library.RivalOf(*one) ? std::to_string(library.RivalOf(*one)->id) : "", "3");
		library.Delete(*three);
		Check("deleted", library.Environment() + (std::filesystem::exists(game + "/mods/gb3") ? " still there" : ""), " SASRT_MODS=gb1");
		library.Turn(*one, false);
		Check("none", library.Environment(), "");
		Check("a name", library.All()[0]->name + " by " + library.All()[0]->maker, "Mod by Me");
	}
} // namespace

void Log(const char* format, ...)
{
	va_list arguments;
	va_start(arguments, format);
	va_end(arguments);
}

int main(int count, char** words)
{
	const std::string game = words[1], address = words[2];
	menu::ChooseLanguage(0);
	std::map<std::string, Choice> site;
	for (int i = 3; i + 2 < count; i += 3)
	{
		site[words[i]] = {words[i], atoll(words[i + 1]), address + words[i], words[i + 2], "", "", 0};
	}
	CheckPlaces();
	CheckTexts();
	CheckFetching(game, site);
	CheckLibrary(game);
	printf(s_wrong ? "%d wrong\n" : "all right\n", s_wrong);
	return s_wrong ? 1 : 0;
}

// The files a screen of the game is made of (its "Siff" files): objects, their movements, letters, texts and pictures.
// Both versions of the game have the same kind; only how they are packed and what their pictures are differs.
#pragma once
#include "pictures.h"
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace art
{
	const double kSceneAspect = 4 / 3.0;   // the iOS version's scenes; places across are parts of their width
	const double kScreenAspect = 16 / 9.0; // the Windows version's

	struct Glyph
	{
		uint32_t picture;
		int x, y, width, height;   // on that picture
		int quadWidth, quadHeight; // as it is drawn
		uint16_t letter;
		int left, step, up;
		uint16_t isShown;
	};

	struct Font
	{
		std::vector<Glyph> glyphs;
		std::vector<uint32_t> displacements;            // the hash table of the letters (see HashTable)
		std::vector<uint32_t> pairDisplacements, pairs; // and of the pairs that stand closer together or further apart
		uint32_t unknownLetter;
		int32_t lineHeight;
	};

	const size_t kGlyphRecord = 0x24;
	const Font& FindFont(const std::vector<std::pair<Id, Font>>& fonts, Id name);

	// One moment of a movement. What lies between two of them is a mix of both.
	struct KeyFrame
	{
		Id name;
		uint32_t time;
		uint8_t colour[4]; // and opacity
		double x, y, scaleX, scaleY;
		uint8_t layer[4];
		double rotation, unknown;
		Bytes cornerColours; // only of a GORD
	};

	struct Movement
	{
		double width, height; // of what moves
		std::vector<KeyFrame> frames;
	};

	// The kinds of objects: TXTR is a picture, TEXT a text, GROP a group of others and GORD a rectangle with a colour
	// in each corner. Where these have what, in bytes from their start:
	struct ObjectLayout
	{
		size_t movement, origin, size;
	};

	const size_t kPictureLayer = 0x30, kTextWidth = 0x2c, kGroupCount = 0x1c, kGroupChildren = 0x20;

	bool IsKnownKind(const std::string& kind);
	ObjectLayout LayoutOf(const std::string& kind);

	struct Object
	{
		std::string kind;
		uint32_t offset; // in the scene's object data
	};

	// A picture as it is drawn at a moment, with everything around it that moves it taken into account.
	struct DrawnPicture
	{
		uint32_t layer; // the highest is drawn first
		Id object, picture;
		double width, height;            // before the transform; everything in heights of the scene
		std::array<double, 6> transform; // x' = [0] x + [1] y + [4], y' = [2] x + [3] y + [5]
		double opacity;
		double colour[3];

		void Middle(double& x, double& y) const;
	};

	// At which moment each object is (0 when it isn't named).
	using Moments = std::unordered_map<Id, double>;

	class Scene
	{
	public:
		explicit Scene(double aspect) : m_aspect(aspect) {}

		virtual ~Scene() = default;

		std::map<std::string, Bytes> chunks; // the parts of the file: OBJS, KFRM, FONT, TEXT, PTEX, SCNE
		std::vector<std::pair<Id, Font>> fonts;
		std::unordered_map<Id, std::string> texts;
		std::unordered_map<Id, Object> objects;

		const Bytes& ObjectData() const { return m_objectData; }

		const Bytes& MovementData() const { return m_movementData; }

		const Object& ObjectOf(Id name) const;
		std::vector<Id> ChildrenOf(const Object& object) const;
		Movement MovementOf(const Object& object) const;

		bool HasPicture(Id name) const { return m_places.count(name) != 0; }

		const Sheet& SheetOf(uint32_t number);        // unpacked when it is first asked for
		const Sheet& SheetWith(Id picture, Cut& cut); // the sheet that a picture is on, and where
		const Picture& PictureOf(Id name);            // to calculate with; stays in memory

		const Picture& LoadedPicture(Id name) const { return m_pictures.at(name); } // (PictureOf was there before)

		struct State
		{
			double width, height, originX, originY, x, y, scaleX, scaleY, rotation, opacity;
			double colour[3];
		};

		State StateOf(Id object, double moment) const;
		void Draw(Id object, const Moments& moments, std::vector<DrawnPicture>& to) const;

	protected:
		struct PlaceOnSheet
		{
			Corners corners;
			uint32_t sheet;
		};

		void ReadChunks(const Bytes& file);
		virtual Sheet UnpackSheet(uint32_t number) const = 0;

		std::unordered_map<Id, PlaceOnSheet> m_places;

	private:
		struct MovementPlace
		{
			uint32_t offset;
			int count;
			double width, height;
		};

		void ReadTexts();
		void ReadMovements();
		void ReadObjects();
		void DrawUnder(Id object, const Moments& moments, const std::array<double, 6>& around, int depth,
			std::vector<DrawnPicture>& to) const;

		const double m_aspect;

		Bytes m_movementData, m_objectData;
		std::unordered_map<Id, MovementPlace> m_movements;
		std::map<uint32_t, Sheet> m_sheets;
		std::map<Id, Picture> m_pictures;
	};

	class PcScene : public Scene
	{
	public:
		// data: the PC version's Data folder; list: that of its Frontend pack (ReadFrontendList); name: such as
		// "newfe/mainfe_en"
		PcScene(const std::string& data, const Bytes& list, const std::string& name);

	private:
		struct Part
		{
			uint32_t offset, size;
		};

		Sheet UnpackSheet(uint32_t number) const override;

		std::vector<Part> m_sheetParts;
	};

	class IosScene : public Scene
	{
	public:
		// folder: with the files that the app keeps of the iOS version; name: such as "pausemenu/pausemenu_en"
		IosScene(const std::string& folder, const std::string& name);

		// whether the app kept it
		static bool IsKept(const std::string& folder, const std::string& name);

		std::map<std::string, Bytes> relocations; // of each chunk the places of the addresses in it

	private:
		struct Part
		{
			uint32_t width, height, bitsPerPixel, kind, offset, size;
		};

		void ReadRelocations(const Bytes& data);
		Sheet UnpackSheet(uint32_t number) const override;

		std::vector<Part> m_sheetParts;
		Bytes m_sheetData;
	};

	const char* const kLanguages[] = {"en", "fr", "ge", "it", "sp"};
} // namespace art

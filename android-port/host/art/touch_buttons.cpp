// The touch buttons of the iOS version, drawn as its own race screen draws them: one picture for each step of a
// movement. All pictures for the race end up together in touch_ios.tex; TouchPictures.h and TouchLayout.h are the
// game's side of it.
#include "art.h"
#include "packs.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <thread>

namespace art
{
	namespace
	{
		// TouchLayout.h's Picture: the kind of button in the third digit from the end, the step in the last two.
		const Id kFirstPicture = 0x70550000, kStepsApart = 0x100;

		enum Kind
		{
			kKind_Drift,
			kKind_SteerArea,
			kKind_SteerKnob,
			kKind_Item,
			kKind_Pause,
			kKind_ArrowsUp,
			kKind_ArrowsDown,
			kKind_Nothing,
		};

		Id NameOf(Kind kind, int step = 0)
		{
			return kFirstPicture + kind * kStepsApart + step;
		}

		Id PartOf(const char* name)
		{
			return Hash(std::string("HUD_1PLAYER_P1\\") + name);
		}

		// A picture to be made: what is drawn, and which part of the scene that is.
		struct Job
		{
			Id name;
			std::vector<DrawnPicture> drawn;
			double middleX, middleY, width, height; // in heights of the scene
			double scale;                           // pixels for the scene's height
			bool hasPauseSign = false;
		};

		// ---- drawing

		// How white the overlying picture is, spread out over a picture that is `margin` larger on all sides.
		struct Mask
		{
			static const int kMargin = 3;
			int width, height;
			std::vector<double> values;

			explicit Mask(const Picture& of)
				: width(of.width + 2 * kMargin), height(of.height + 2 * kMargin), values(size_t(width) * height)
			{
				for (int y = 0; y < of.height; ++y)
				{
					for (int x = 0; x < of.width; ++x)
					{
						values[(y + kMargin) * width + x + kMargin] = of.At(x, y)[3] > 200;
					}
				}
			}

			double Of(int x, int y) const { return values[(y + kMargin) * width + x + kMargin]; }

			// Of the places in a small circle around each: the least, or the mean.
			void Replace(bool byMean)
			{
				std::vector<double> result(values.size());
				for (int y = 0; y < height; ++y)
				{
					for (int x = 0; x < width; ++x)
					{
						double least = 1, sum = 0;
						int count = 0;
						for (int down = -2; down <= 2; ++down)
						{
							for (int right = -2; right <= 2; ++right)
							{
								if (down * down + right * right < 6)
								{
									const double value =
										values[(y - down + height) % height * width + (x - right + width) % width];
									least = std::min(least, value);
									sum += value;
									++count;
								}
							}
						}
						result[y * width + x] = byMean ? sum / count : least;
					}
				}
				values = std::move(result);
			}
		};

		bool HaveSameShape(const Picture& a, const Picture& b)
		{
			if (a.width != b.width || a.height != b.height)
			{
				return false;
			}
			const int pixels = a.width * a.height;
			double difference = 0, covered = 0;
			for (int i = 0; i < pixels; ++i)
			{
				difference += fabs(a.values[4 * i + 3] - b.values[4 * i + 3]);
				covered += b.values[4 * i + 3] > 200;
			}
			return difference / pixels <= 4 && covered / pixels >= .1;
		}

		bool AreAtTheSamePlace(const DrawnPicture& a, const DrawnPicture& b)
		{
			if (a.width != b.width || a.height != b.height)
			{
				return false;
			}
			for (int i = 0; i < 6; ++i)
			{
				if (!(fabs(b.transform[i] - a.transform[i]) <= 1e-4 + 1e-5 * fabs(a.transform[i])))
				{
					return false;
				}
			}
			return true;
		}

		// A button is a blue one over a red one, and along the soft edge of the blue one the red would show. There the
		// red one is left out, as far as the blue one is there.
		Picture WithoutCoveredEdge(const Picture& under, const Picture& over, double overOpacity)
		{
			Mask mask(over);
			mask.Replace(false);
			mask.Replace(true);
			Picture result = under;
			for (int y = 0; y < result.height; ++y)
			{
				for (int x = 0; x < result.width; ++x)
				{
					const double kept = 1 - overOpacity / 255 * (1 - mask.Of(x, y));
					for (int c = 0; c < 4; ++c)
					{
						result.At(x, y)[c] *= kept;
					}
				}
			}
			return result;
		}

		// Where a place in the scene is in a picture that is drawn there, in its pixels.
		class PlaceInPicture
		{
		public:
			PlaceInPicture(const DrawnPicture& drawn, const Picture& picture)
				: m_drawn(drawn), m_picture(picture),
				  m_area(drawn.transform[0] * drawn.transform[3] - drawn.transform[1] * drawn.transform[2])
			{
			}

			bool Find(double sceneX, double sceneY, double& x, double& y) const
			{
				const std::array<double, 6>& t = m_drawn.transform;
				const double right = sceneX - t[4], down = sceneY - t[5];
				x = (t[3] * right - t[1] * down) / m_area / m_drawn.width * m_picture.width - .5;
				y = (-t[2] * right + t[0] * down) / m_area / m_drawn.height * m_picture.height - .5;
				if (!(x > -.5 && x < m_picture.width - .5 && y > -.5 && y < m_picture.height - .5))
				{
					return false;
				}
				x = std::max(0.0, std::min(m_picture.width - 1.0, x));
				y = std::max(0.0, std::min(m_picture.height - 1.0, y));
				return true;
			}

		private:
			const DrawnPicture& m_drawn;
			const Picture& m_picture;
			double m_area;
		};

		void AddColourAt(const Picture& from, double x, double y, double sum[4])
		{
			const int left = int(x), top = int(y);
			const int right = std::min(left + 1, from.width - 1), bottom = std::min(top + 1, from.height - 1);
			const double across = x - left, down = y - top;
			for (int c = 0; c < 4; ++c)
			{
				sum[c] += (from.At(left, top)[c] * (1 - across) + from.At(right, top)[c] * across) * (1 - down) +
						  (from.At(left, bottom)[c] * (1 - across) + from.At(right, bottom)[c] * across) * down;
			}
		}

		const int kSamples = 3; // each way in a pixel

		void DrawOver(Picture& image, const Job& job, const DrawnPicture& drawn, const Picture& picture)
		{
			const PlaceInPicture place(drawn, picture);
			const double left = job.middleX - job.width / 2, top = job.middleY - job.height / 2;
			for (int y = 0; y < image.height; ++y)
			{
				for (int x = 0; x < image.width; ++x)
				{
					double colour[4] = {};
					bool isCovered = false;
					for (int i = 0; i < kSamples * kSamples; ++i)
					{
						const double sceneX = (x * kSamples + i % kSamples + .5) / kSamples / job.scale + left;
						const double sceneY = (y * kSamples + i / kSamples + .5) / kSamples / job.scale + top;
						double pictureX, pictureY;
						if (place.Find(sceneX, sceneY, pictureX, pictureY))
						{
							AddColourAt(picture, pictureX, pictureY, colour);
							isCovered = true;
						}
					}
					if (!isCovered)
					{
						continue;
					}
					for (int c = 0; c < 4; ++c)
					{
						colour[c] /= kSamples * kSamples;
						if (c < 3)
						{
							colour[c] *= drawn.colour[c] / 255;
						}
						colour[c] *= drawn.opacity / 255;
					}
					double* const to = image.At(x, y);
					const double shown = 1 - colour[3] / 255; // of what is behind it
					for (int c = 0; c < 4; ++c)
					{
						to[c] = to[c] * shown + colour[c];
					}
				}
			}
		}

		// The pause sign is a text in the scene, with a font of its own: two bars, as measured on a picture of the
		// game.
		void DrawPauseSign(Picture& image)
		{
			const double kFromMiddle = .073, kHalfWidth = .038, kHalfHeight = .155; // in widths of the button
			const int size = image.height;
			for (int y = 0; y < size; ++y)
			{
				for (int x = 0; x < image.width; ++x)
				{
					double covered = 0;
					for (int i = 0; i < kSamples * kSamples; ++i)
					{
						const double across = (x * kSamples + i % kSamples + .5) / kSamples / size - .5;
						const double down = (y * kSamples + i / kSamples + .5) / kSamples / size - .5;
						covered += fabs(fabs(across) - kFromMiddle) < kHalfWidth && fabs(down) < kHalfHeight;
					}
					covered /= kSamples * kSamples;
					for (int c = 0; c < 4; ++c)
					{
						double& value = image.At(x, y)[c];
						value = value * (1 - covered) + 255 * covered;
					}
				}
			}
		}

		// The scene's pictures have to be loaded already: this runs on several threads at once.
		Picture DrawJob(const Scene& scene, const Job& job)
		{
			std::vector<DrawnPicture> visible;
			std::copy_if(job.drawn.begin(), job.drawn.end(), std::back_inserter(visible),
				[](const DrawnPicture& drawn)
				{
					const std::array<double, 6>& t = drawn.transform;
					return drawn.opacity > 0 && t[0] * t[3] != t[1] * t[2];
				});
			std::stable_sort(visible.begin(), visible.end(),
				[](const DrawnPicture& a, const DrawnPicture& b) { return a.layer > b.layer; });

			Picture image(int(nearbyint(job.width * job.scale)), int(nearbyint(job.height * job.scale)));
			for (auto drawn = visible.begin(); drawn != visible.end(); ++drawn)
			{
				const Picture& picture = scene.LoadedPicture(drawn->picture);
				const auto over = std::find_if(drawn + 1, visible.end(),
					[&](const DrawnPicture& other)
					{
						return AreAtTheSamePlace(*drawn, other) &&
							   HaveSameShape(picture, scene.LoadedPicture(other.picture));
					});
				if (over == visible.end())
				{
					DrawOver(image, job, *drawn, picture);
				}
				else
				{
					const Picture& above = scene.LoadedPicture(over->picture);
					DrawOver(image, job, *drawn, WithoutCoveredEdge(picture, above, over->opacity));
				}
			}
			if (job.hasPauseSign)
			{
				DrawPauseSign(image);
			}
			return image;
		}

		std::vector<OwnedPicture> DrawAll(Scene& scene, const std::vector<Job>& jobs)
		{
			for (const Job& job : jobs)
			{
				for (const DrawnPicture& drawn : job.drawn)
				{
					if (drawn.opacity > 0)
					{
						scene.PictureOf(drawn.picture);
					}
				}
			}
			const int kThreads = 6;
			std::vector<OwnedPicture> pictures(jobs.size());
			std::atomic<size_t> next{0};
			std::vector<std::thread> threads;
			for (int i = 0; i < kThreads; ++i)
			{
				threads.emplace_back(
					[&]
					{
						for (size_t number = next++; number < jobs.size(); number = next++)
						{
							pictures[number] = {jobs[number].name, DrawJob(scene, jobs[number])};
						}
					});
			}
			for (std::thread& thread : threads)
			{
				thread.join();
			}
			return pictures;
		}

		// ---- the buttons

		class Buttons
		{
		public:
			explicit Buttons(Scene& scene) : m_scene(scene) {}

			std::vector<Job> jobs;

			// A round button that goes from blue to red: its movement starts at `start` and takes so many steps.
			void AddRound(
				Kind kind, const char* anchor, const char* group, const char* ring, int start, int steps, double size)
			{
				for (int step = 0; step <= steps; ++step)
				{
					Moments moments;
					moments[PartOf(group)] = start + step;
					for (Id picture : PicturesUnder(PartOf(group)))
					{
						moments[picture] = start + step;
					}
					AddInRing(
						NameOf(kind, step), DrawnUnder(PartOf(group), PartOf(anchor), moments), PartOf(ring), size);
					jobs.back().hasPauseSign = kind == kKind_Pause;
				}
			}

			// One of the pause menu's round buttons, once the menu has come in: blue, or red as it is pressed.
			void AddOfPauseMenu(Id name, const char* group, const char* ring, bool isPressed, double size)
			{
				const Id menu = Hash("PAUSEMENU\\MAIN");
				std::vector<Id> all, inside;
				CollectUnder(menu, false, 0, all);
				CollectUnder(Hash(group), false, 0, inside);
				Moments moments;
				for (Id object : all)
				{
					moments[object] = MomentOf(object, "ANIM_ON_END");
				}
				// (what is in the button goes by the button's own time)
				for (Id object : inside)
				{
					moments[object] = MomentOf(Hash(group), isPressed ? "PRESS_END" : "PRESS_START");
				}
				std::vector<DrawnPicture> drawn;
				m_scene.Draw(menu, moments, drawn);
				drawn.erase(std::remove_if(drawn.begin(), drawn.end(), [&](const DrawnPicture& picture)
								{ return std::count(inside.begin(), inside.end(), picture.object) == 0; }),
					drawn.end());
				AddInRing(name, drawn, Hash(ring), size);
			}

			// The sign of the last button goes to its middle: it stands higher, over a word.
			void CentreSign()
			{
				Job& job = jobs.back();
				for (DrawnPicture& drawn : job.drawn)
				{
					double x, y;
					drawn.Middle(x, y);
					if (fabs(drawn.transform[3]) * drawn.height < job.height * .6 && fabs(y - job.middleY) < job.height * .3)
					{
						drawn.transform[4] += job.middleX - x;
						drawn.transform[5] += job.middleY - y;
					}
				}
			}

			// The wheel as it stands there, in one picture.
			void AddWholeWheel()
			{
				const Moments moments = {{PartOf("STEER_DOME"), 80}, {PartOf("STEER_ITEM"), 80}};
				AddInRing(0, DrawnUnder(PartOf("STEER"), PartOf("ANCHOR_BOTTOMLEFT"), moments), PartOf("STEER_SURROUND"), 368);
			}

			// One of the Windows version's, once it has come in. Its largest picture is as large as the button.
			void AddOfWindows(const char* group, double size)
			{
				std::vector<Id> all;
				CollectUnder(PartOf(group), false, 0, all);
				Moments moments;
				for (Id object : all)
				{
					moments[object] = MomentOf(object, "ANIM_ON_END");
				}
				std::vector<DrawnPicture> drawn;
				m_scene.Draw(PartOf(group), moments, drawn);
				const auto isLess = [](const DrawnPicture& a, const DrawnPicture& b)
				{
					return a.opacity * a.width < b.opacity * b.width;
				};
				const auto largest = std::max_element(drawn.begin(), drawn.end(), isLess);
				if (largest == drawn.end())
				{
					Fail("a button is missing in the PC version");
				}
				AddInRing(0, drawn, largest->object, size);
			}

			// The area that the thumb moves in, and apart from it the knob: cut to the square that the Windows
			// version's has.
			void AddSteering()
			{
				const Id group = PartOf("STEER"), anchor = PartOf("ANCHOR_BOTTOMLEFT"), ring = PartOf("STEER_SURROUND");
				const Id dome = PartOf("STEER_DOME"), item = PartOf("STEER_ITEM");
				const auto isKnob = [&](const DrawnPicture& drawn)
				{
					return drawn.object == dome || drawn.object == item;
				};

				std::vector<DrawnPicture> area = DrawnUnder(group, anchor, {});
				area.erase(std::remove_if(area.begin(), area.end(), isKnob), area.end());
				AddInRing(NameOf(kKind_SteerArea), area, ring, 368);

				const double knobSize = jobs.back().width * 93.5 / 224.6 * 1.02;
				for (int step = 0; step <= 10; ++step)
				{
					const Moments moments = {{dome, 80 + step * 1.1}, {item, 80 + step}};
					std::vector<DrawnPicture> knob = DrawnUnder(group, anchor, moments);
					knob.erase(std::remove_if(knob.begin(), knob.end(), std::not_fn(isKnob)), knob.end());
					if (knob.empty())
					{
						Fail("the steering wheel is missing in the iOS version");
					}
					double x, y;
					knob[0].Middle(x, y);
					jobs.push_back({NameOf(kKind_SteerKnob, step), knob, x, y, knobSize, knobSize, 200 / knobSize});
				}
			}

			// Step 0 is empty, 1 to 10 the dome comes with an item, 11 to 20 it goes red.
			void AddItem(int steps = 20)
			{
				const Id blue = 0x38dc6ad2, red = 0x0d639b0e, plus = 0x8900aa2d;
				const Id colour = PartOf("WEAPONBUTTON_COLOUR"), behindItem = PartOf("WEAPON_BACK_GROUP");
				const std::vector<Id> behind = PicturesUnder(behindItem);
				for (int step = 0; step <= steps; ++step)
				{
					const double redness = 215 + std::max(step - 10, 0);
					const Moments moments = {{PartOf("WEAPON_V2"), 0}, {behindItem, 20},
						{colour, step == 0 ? 0 : std::min(10 + step, 20)}, {blue, redness}, {red, redness}};
					std::vector<DrawnPicture> drawn = DrawnUnder(PartOf("ITEM"), PartOf("ANCHOR_BOTTOMRIGHT"), moments);
					drawn.erase(std::remove_if(drawn.begin(), drawn.end(),
									[&](const DrawnPicture& picture)
									{
										const bool isBehind =
											std::count(behind.begin(), behind.end(), picture.object) != 0;
										return !isBehind && !(picture.object == plus && step == 0);
									}),
						drawn.end());
					AddInRing(NameOf(kKind_Item, step), drawn, PartOf("WEAPON_RING"), 200);
				}
			}

			// The arrows over the item button: one turn of their loop. Those under it are the same ones upside down.
			void AddArrows()
			{
				const int kSteps = 30, kArrows = 5;
				const Id group = PartOf("ARROWUP_ANIM");
				for (int step = 0; step < kSteps; ++step)
				{
					Moments moments = {{group, 44}};
					for (Id picture : PicturesUnder(group))
					{
						moments[picture] = 45 + 5 * step;
					}
					const std::vector<DrawnPicture> arrows = DrawnUnder(group, PartOf("ANCHOR_BOTTOMRIGHT"), moments);
					if (arrows.empty())
					{
						Fail("the arrows are missing in the iOS version");
					}
					double sumOfX = 0, top = 1e9, bottom = -1e9;
					for (const DrawnPicture& arrow : arrows)
					{
						double x, y;
						arrow.Middle(x, y);
						sumOfX += x;
						top = std::min(top, y);
						bottom = std::max(bottom, y);
					}
					jobs.push_back(
						{NameOf(kKind_ArrowsUp, step), arrows, sumOfX / kArrows, (top + bottom) / 2, .1, .1452, 1322});
				}
			}

		private:
			// When an object's movement comes to the key frame with a name; 0 without one.
			double MomentOf(Id object, const char* frame) const
			{
				const Object& found = m_scene.ObjectOf(object);
				if (IsKnownKind(found.kind))
				{
					for (const KeyFrame& key : m_scene.MovementOf(found).frames)
					{
						if (key.name == Hash(frame))
						{
							return key.time;
						}
					}
				}
				return 0;
			}

			void CollectUnder(Id name, bool onlyPictures, int depth, std::vector<Id>& to) const
			{
				const auto found = m_scene.objects.find(name);
				if (found == m_scene.objects.end() || depth > 30)
				{
					return;
				}
				if (!onlyPictures || found->second.kind == "TXTR")
				{
					to.push_back(name);
				}
				for (Id child : m_scene.ChildrenOf(found->second))
				{
					CollectUnder(child, onlyPictures, depth + 1, to);
				}
			}

			std::vector<Id> PicturesUnder(Id group) const
			{
				std::vector<Id> result;
				CollectUnder(group, true, 0, result);
				return result;
			}

			// What the scene draws of a button, at its place: everything that has a moment of its own is named in
			// `moments`, and the buttons themselves have come in.
			std::vector<DrawnPicture> DrawnUnder(Id group, Id anchor, Moments moments) const
			{
				for (const char* name : {"ANCHOR_BOTTOMLEFT", "ANCHOR_BOTTOMRIGHT", "ANCHOR_TOPRIGHT"})
				{
					moments.emplace(PartOf(name), 110);
				}
				for (const char* name : {"STEER", "DRIFT", "PAUSE", "ITEM"})
				{
					moments.emplace(PartOf(name), 10);
				}
				std::vector<DrawnPicture> all, result;
				m_scene.Draw(anchor, moments, all);
				std::vector<Id> inside;
				CollectUnder(group, false, 0, inside);
				std::copy_if(all.begin(), all.end(), std::back_inserter(result), [&](const DrawnPicture& drawn)
					{ return std::count(inside.begin(), inside.end(), drawn.object) != 0; });
				return result;
			}

			// The picture is the square around the button's ring, so many pixels wide.
			void AddInRing(Id name, const std::vector<DrawnPicture>& drawn, Id ring, double size)
			{
				const auto found = std::find_if(
					drawn.begin(), drawn.end(), [&](const DrawnPicture& picture) { return picture.object == ring; });
				if (found == drawn.end())
				{
					Fail("a button is missing in the iOS version");
				}
				double x, y;
				found->Middle(x, y);
				const double width = fabs(found->transform[3]) * found->height;
				jobs.push_back({name, drawn, x, y, width, width, size / width});
			}

			Scene& m_scene;
		};

		// All pictures on one sheet, as a texture pack of the game's own kind (ST_EmTextureManager.cpp).
		void SaveTexturePack(const std::string& path, const std::vector<OwnedPicture>& pictures)
		{
			std::vector<NamedPicture> highestFirst;
			for (const OwnedPicture& owned : pictures)
			{
				highestFirst.push_back({owned.name, &owned.picture});
			}
			std::stable_sort(highestFirst.begin(), highestFirst.end(),
				[](const NamedPicture& a, const NamedPicture& b) { return a.picture->height > b.picture->height; });
			const PictureSheet sheet(highestFirst);
			std::vector<PlacedPicture> places = sheet.places;
			for (const PlacedPicture& place : sheet.places)
			{
				if (place.name / kStepsApart == NameOf(kKind_ArrowsUp) / kStepsApart)
				{
					const Id name = place.name + NameOf(kKind_ArrowsDown) - NameOf(kKind_ArrowsUp);
					places.push_back({name, place.left, place.top + place.height, place.width, -place.height});
				}
			}

			Bytes records;
			AddU32(records, uint32_t(places.size()));
			AddU32(records, 1); // one sheet
			AddU32(records, 0); // TouchPictures.h sets the addresses
			for (const PlacedPicture& place : places)
			{
				sheet.AddRecord(records, place);
			}
			const Bytes dds = sheet.Dds();
			Bytes file = {'T', 'I', 'O', 'S'};
			AddU32(file, uint32_t(8 + records.size() + 8)); // where the .dds starts
			Append(file, records);
			AddU32(file, 0);
			AddU32(file, uint32_t(dds.size() + sheet.pixels.size()));
			Append(file, dds);
			SaveFile(path, file, sheet.pixels);
		}

		// "Tap to continue" in each language, by what the Windows version says at that place.
		std::vector<TextPair> IntroductionTexts(const std::string& data, const Bytes& list, const std::string& ios)
		{
			const Id kTapToContinue = 0x58fcc9f2;
			std::vector<TextPair> texts;
			for (const std::string language : kLanguages)
			{
				PcScene pcScene(data, list, "track_intro/track_intro_" + language);
				IosScene iosScene(ios, "iostrack_intro/iostrack_intro_" + language);
				std::string pc = pcScene.texts[kTapToContinue];
				const size_t start = pc.find_first_not_of("\xef\x80"); // the picture of a key
				pc.erase(0, std::min(start, pc.size()));
				texts.push_back({pc, iosScene.texts[kTapToContinue]});
			}
			return texts;
		}
	} // namespace

	namespace
	{
		void SaveAsPng(const Picture& picture, const std::string& path)
		{
			Bytes pixels;
			for (int pixel = 0; pixel < picture.width * picture.height; ++pixel)
			{
				const double* const from = &picture.values[4 * size_t(pixel)];
				for (int c = 0; c < 4; ++c)
				{
					const double value = c == 3 || from[3] <= 0 ? from[c] : from[c] / from[3] * 255;
					pixels.push_back(uint8_t(nearbyint(std::max(0.0, std::min(255.0, value)))));
				}
			}
			SavePng(path, picture.width, picture.height, 4, pixels);
		}
	} // namespace

	void MakeIosButtonPictures(const std::string& ios, const std::string& out)
	{
		IosScene scene(ios, "ioshud_elements/ioshud_elements_en");
		Buttons buttons(scene);
		buttons.AddWholeWheel();
		buttons.AddRound(kKind_Drift, "ANCHOR_BOTTOMRIGHT", "DRIFT", "DRIFT_SURROUND", 460, 0, 368);
		buttons.AddItem(0);
		buttons.AddRound(kKind_Pause, "ANCHOR_TOPRIGHT", "PAUSE", "PAUSE_SURROUND", 20, 0, 180);
		const char* const kNames[] = {"wheel", "drift", "item", "pause"};
		const std::vector<OwnedPicture> pictures = DrawAll(scene, buttons.jobs);
		for (size_t i = 0; i < pictures.size(); ++i)
		{
			SaveAsPng(pictures[i].picture, out + "/" + kNames[i] + ".png");
		}
	}

	void MakeWindowsButtonPictures(const std::string& data, const std::string& out)
	{
		PcScene scene(data, ReadFrontendList(data), "hud_elements/hud_elements_en");
		Buttons buttons(scene);
		const std::pair<const char*, const char*> kGroups[] = {{"wheel", "TABLET_STEERING"}, {"drift", "TABLET_ACCELERATION"},
			{"item", "TABLET_WEAPON"}, {"pause", "TABLET_PAUSE"}, {"stunt", "TABLET_STUNT"},
			{"lookback", "TABLET_REAR_VIEW"}};
		for (const auto& group : kGroups)
		{
			buttons.AddOfWindows(group.second, 300);
		}
		const std::vector<OwnedPicture> pictures = DrawAll(scene, buttons.jobs);
		for (size_t i = 0; i < pictures.size(); ++i)
		{
			SaveAsPng(pictures[i].picture, out + "/" + kGroups[i].first + ".png");
		}
	}

	std::vector<OwnedPicture> MakeButtons(IosScene& hudElements)
	{
		Buttons buttons(hudElements);
		buttons.AddRound(kKind_Drift, "ANCHOR_BOTTOMRIGHT", "DRIFT", "DRIFT_SURROUND", 460, 10, 368);
		buttons.AddRound(kKind_Pause, "ANCHOR_TOPRIGHT", "PAUSE", "PAUSE_SURROUND", 20, 10, 180);
		buttons.AddSteering();
		buttons.AddItem();
		buttons.AddArrows();
		return DrawAll(hudElements, buttons.jobs);
	}

	void MakeTestButtons(const std::string& ios, const std::string& out)
	{
		struct Wanted
		{
			const char *file, *group, *ring;
			bool isPressed, isSmall;
		};

		const char *const kResume = "PAUSEMENU\\RESUME_GROUP", *const kResumeRing = "PAUSEMENU\\RESUME_RING";
		const char *const kQuit = "PAUSEMENU\\QUIT_GROUP", *const kQuitRing = "PAUSEMENU\\QUIT_RING";
		const Wanted kWanted[] = {
			{"exit", kQuit, kQuitRing, false, true},
			{"exit_red", kQuit, kQuitRing, true, true},
			{"resume", kResume, kResumeRing, false, false},
			{"resume_red", kResume, kResumeRing, true, false},
			{"quit", kQuit, kQuitRing, false, false},
			{"quit_red", kQuit, kQuitRing, true, false},
		};
		IosScene menu(ios, "pausemenu/pausemenu_en");
		Buttons buttons(menu);
		for (const Wanted& wanted : kWanted)
		{
			buttons.AddOfPauseMenu(0, wanted.group, wanted.ring, wanted.isPressed, wanted.isSmall ? 260 : 420);
			if (wanted.isSmall)
			{
				buttons.CentreSign();
			}
		}
		const std::vector<OwnedPicture> pictures = DrawAll(menu, buttons.jobs);
		for (size_t i = 0; i < pictures.size(); ++i)
		{
			SaveAsPng(pictures[i].picture, out + "/" + kWanted[i].file + ".png");
		}
	}

	void MakeTouchScreens(const std::string& data, const std::string& ios, const std::string& out)
	{
		const Bytes list = ReadFrontendList(data);
		IosScene iosRaceScreen(ios, "ioshud_elements/ioshud_elements_en");
		PcScene pcRaceScreen(data, list, "hud_elements/hud_elements_en");
		const Letters letters(pcRaceScreen);

		std::vector<OwnedPicture> pictures;
		pictures.push_back({NameOf(kKind_Nothing), Picture(8, 8)});
		AddBadges(pcRaceScreen, pictures);
		MakeRaceScreen(iosRaceScreen, pcRaceScreen, letters, out + "/hud_ios.bin", pictures);
		for (OwnedPicture& button : MakeButtons(iosRaceScreen))
		{
			pictures.push_back(std::move(button));
		}
		SaveTexturePack(out + "/touch_ios.tex", pictures);

		IosScene iosIntroduction(ios, "iostrack_intro/iostrack_intro_en");
		PcScene pcIntroduction(data, list, "track_intro/track_intro_en");
		MakeIntroduction(iosIntroduction, pcIntroduction, iosRaceScreen, letters, IntroductionTexts(data, list, ios),
			out + "/intro_ios.bin");
		MakePauseMenu(ios, letters, out + "/pause_ios.bin");
	}
} // namespace art

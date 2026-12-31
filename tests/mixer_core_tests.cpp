#include "core/app-channel.hpp"
#include "core/audio-ring-buffer.hpp"
#include "core/gain-math.hpp"
#include "core/mixer-engine.hpp"
#include "core/process-tree.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <vector>

using namespace obs_app_mixer;

namespace {

int gFailures = 0;

void expect(bool cond, const char *msg, int line)
{
	if (!cond) {
		std::cerr << "[FAIL] line " << line << ": " << msg << "\n";
		++gFailures;
	}
}

void expectNear(float a, float b, float eps, const char *msg, int line)
{
	if (std::fabs(a - b) > eps) {
		std::cerr << "[FAIL] line " << line << ": " << msg << " (got " << a << ", expected " << b << ")\n";
		++gFailures;
	}
}

#define EXPECT(cond) expect((cond), #cond, __LINE__)
#define EXPECT_NEAR(a, b, eps) expectNear((a), (b), (eps), #a " ~= " #b, __LINE__)

void testGainMath()
{
	EXPECT_NEAR(dbToLinear(0.0f), 1.0f, 1e-5f);
	EXPECT_NEAR(dbToLinear(-6.0206f), 0.5f, 1e-3f);
	EXPECT_NEAR(dbToLinear(kMinDb), 0.0f, 1e-6f);
	EXPECT_NEAR(dbToLinear(-100.0f), 0.0f, 1e-6f);

	EXPECT_NEAR(linearToDb(1.0f), 0.0f, 1e-4f);
	EXPECT_NEAR(linearToDb(0.0f), kMinDb, 1e-4f);

	// Slider mapping roundtrip
	EXPECT_NEAR(sliderNormToDb(0.0f), kMinDb, 1e-4f);
	EXPECT_NEAR(sliderNormToDb(kUnitySliderPos), 0.0f, 1e-4f);
	EXPECT_NEAR(sliderNormToDb(1.0f), kMaxDb, 1e-4f);

	for (float db : {-45.0f, -24.0f, -12.0f, -3.0f, 0.0f, 6.0f, 12.0f}) {
		const float norm = dbToSliderNorm(db);
		const float roundtrip = sliderNormToDb(norm);
		EXPECT_NEAR(roundtrip, db, 0.05f);
	}

	// Extended boost (+30 dB) slider mapping roundtrip (unity 0 dB stays at 80%)
	EXPECT_NEAR(sliderNormToDb(kUnitySliderPos, kExtendedMaxDb), 0.0f, 1e-4f);
	EXPECT_NEAR(sliderNormToDb(1.0f, kExtendedMaxDb), kExtendedMaxDb, 1e-4f);
	for (float db : {-24.0f, 0.0f, 6.0f, 15.0f, 24.0f, 30.0f}) {
		const float norm = dbToSliderNorm(db, kExtendedMaxDb);
		const float roundtrip = sliderNormToDb(norm, kExtendedMaxDb);
		EXPECT_NEAR(roundtrip, db, 0.05f);
	}

	// Soft limiter: transparent below 0.90, strictly bounded < 1.0 above
	EXPECT_NEAR(softLimitSample(0.5f), 0.5f, 1e-6f);
	EXPECT_NEAR(softLimitSample(-0.85f), -0.85f, 1e-6f);
	EXPECT(softLimitSample(2.5f) > 0.90f && softLimitSample(2.5f) < 1.0f);
	EXPECT(softLimitSample(-3.0f) < -0.90f && softLimitSample(-3.0f) > -1.0f);
}

void testRingBuffer()
{
	AudioRingBuffer rb(1024);
	EXPECT(rb.capacityFrames() == 1024);
	EXPECT(rb.availableFrames() == 0);

	// Push and read across wrap-around boundary
	std::vector<float> in(700 * 2);
	for (size_t i = 0; i < 700; ++i) {
		in[i * 2] = static_cast<float>(i);
		in[i * 2 + 1] = -static_cast<float>(i);
	}
	EXPECT(rb.pushInterleaved(in.data(), 700) == 700);
	EXPECT(rb.availableFrames() == 700);

	std::vector<float> out(500 * 2, 0.0f);
	EXPECT(rb.readInterleaved(out.data(), 500) == 500);
	EXPECT_NEAR(out[0], 0.0f, 1e-6f);
	EXPECT_NEAR(out[499 * 2], 499.0f, 1e-6f);
	EXPECT_NEAR(out[499 * 2 + 1], -499.0f, 1e-6f);
	EXPECT(rb.availableFrames() == 200);

	// Push again to force wrap-around
	EXPECT(rb.pushInterleaved(in.data(), 700) == 700);
	EXPECT(rb.availableFrames() == 900);

	// Trim drift control
	const size_t dropped = rb.trimIfExceeds(800, 300);
	EXPECT(dropped == 600);
	EXPECT(rb.availableFrames() == 300);

	std::vector<float> tail(300 * 2, 0.0f);
	EXPECT(rb.readInterleaved(tail.data(), 300) == 300);
	// Last 300 frames of second push are indices 400..699
	EXPECT_NEAR(tail[0], 400.0f, 1e-6f);
	EXPECT_NEAR(tail[299 * 2], 699.0f, 1e-6f);
	EXPECT(rb.availableFrames() == 0);
}

void testProcessTreeDeduplication()
{
	std::vector<ProcessNode> nodes = {
		{100, 4, "explorer.exe"},      {200, 100, "chrome.exe"}, // Chrome browser main (has window)
		{201, 200, "chrome.exe"},                                // Chrome AudioService child (plays audio)
		{202, 200, "chrome.exe"},                                // Chrome renderer child
		{300, 100, "discord.exe"},                               // Discord main (has window)
		{301, 300, "discord.exe"},                               // Discord voice engine
		{400, 100, "obs64.exe"},                                 // OBS itself (must be excluded)
		{401, 400, "obs-browser.exe"},                           // OBS child browser source (must be excluded!)
		{500, 100, "game.exe"},
	};

	// Both parent (300) and child (301) have sessions -> only 300 should survive!
	// Both obs64 (400) and obs-browser (401) -> both excluded!
	// Chrome child (201) without parent (200) in candidates -> 201 survives!
	const std::vector<uint32_t> candidates = {201, 300, 301, 400, 401, 500, 500};
	const std::vector<uint32_t> dedup = deduplicateProcessTrees(nodes, candidates, 400);

	EXPECT(dedup.size() == 3);
	EXPECT(dedup[0] == 201);
	EXPECT(dedup[1] == 300);
	EXPECT(dedup[2] == 500);

	// Display window lookup walks up from Chrome AudioService (201) to Chrome main window (200)
	const uint32_t displayPid =
		findDisplayWindowPid(201, nodes, [](uint32_t pid) { return pid == 200 || pid == 300; });
	EXPECT(displayPid == 200);

	// Steam / launcher case: steam.exe (600) spawns deadlock.exe (601) and steamwebhelper.exe (602 -> 603).
	// Even when steam.exe and explorer.exe both have audio sessions, steam.exe and explorer.exe must yield
	// to deadlock.exe and steamwebhelper.exe so the game is captured independently without double audio.
	std::vector<ProcessNode> launcherNodes = {
		{100, 4, "explorer.exe"},         {600, 100, "steam.exe"},          {601, 600, "deadlock.exe"},
		{602, 600, "steamwebhelper.exe"}, {603, 602, "steamwebhelper.exe"}, {700, 100, "custom_launcher.exe"},
		{701, 700, "indie_game.exe"},     {800, 100, "rpg_game.exe"},       {801, 800, "embedded_browser.exe"},
	};
	const std::vector<uint32_t> launcherCandidates = {100, 600, 601, 602, 603, 700, 701, 800, 801};
	const std::unordered_set<uint32_t> activePids = {600, 601, 602, 701, 800, 801}; // 700 is inactive
	const std::vector<uint32_t> launcherDedup =
		deduplicateProcessTrees(launcherNodes, launcherCandidates, 0, activePids, {});

	// Expected survivors:
	// - 601 (deadlock.exe) — steam.exe yields
	// - 602 (steamwebhelper.exe root) — steam.exe yields, 603 deduplicated into 602
	// - 701 (indie_game.exe) — inactive unknown launcher 700 yields to active child 701
	// - 800 (rpg_game.exe) — active game keeps its embedded helper 801 inside its tree
	EXPECT(launcherDedup.size() == 4);
	EXPECT(launcherDedup[0] == 601);
	EXPECT(launcherDedup[1] == 602);
	EXPECT(launcherDedup[2] == 701);
	EXPECT(launcherDedup[3] == 800);
}

void testMixerEngineMixingAndControls()
{
	MixerEngine engine(48000);

	ProcessMetadata gameMeta;
	gameMeta.pid = 1001;
	gameMeta.exeName = "Game.exe";
	gameMeta.exeKey = "game.exe";
	gameMeta.windowTitle = "Counter-Strike 2";

	ProcessMetadata discordMeta;
	discordMeta.pid = 2002;
	discordMeta.exeName = "Discord.exe";
	discordMeta.exeKey = "discord.exe";
	discordMeta.windowTitle = "Discord";

	auto gameCh = engine.upsertProcessChannel(gameMeta);
	auto discordCh = engine.upsertProcessChannel(discordMeta);
	EXPECT(gameCh != nullptr && discordCh != nullptr);

	constexpr size_t kBlock = 480;
	std::vector<float> gameAudio(kBlock * 2, 0.25f);
	std::vector<float> discordAudio(kBlock * 2, 0.20f);
	std::vector<float> mixL(kBlock, 0.0f);
	std::vector<float> mixR(kBlock, 0.0f);

	// 1. Both unmuted at 0 dB -> sum should be 0.45
	gameCh->pushAudioInterleaved(gameAudio.data(), kBlock);
	discordCh->pushAudioInterleaved(discordAudio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.45f, 1e-4f);
	EXPECT_NEAR(mixR[kBlock - 1], 0.45f, 1e-4f);

	// 2. Lower game by -6.0206 dB (~0.5x) -> smooth ramp settles to 0.125 + 0.20 = 0.325
	engine.setChannelGainDb(gameCh->channelId(), -6.0206f);
	gameCh->pushAudioInterleaved(gameAudio.data(), kBlock);
	discordCh->pushAudioInterleaved(discordAudio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.325f, 2e-3f);
	// Check de-zippering ramp (first sample should still be close to previous gain, not an instant jump)
	EXPECT(mixL[0] > 0.40f && mixL[0] < 0.45f);

	// 3. Mute Discord -> only game (0.125) remains, while Discord pre-fader VU still detects sound!
	engine.setChannelMuted(discordCh->channelId(), true);
	gameCh->pushAudioInterleaved(gameAudio.data(), kBlock);
	discordCh->pushAudioInterleaved(discordAudio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.125f, 2e-3f);

	const auto discordSnap = discordCh->snapshot();
	EXPECT(discordSnap.muted);
	EXPECT(discordSnap.preFaderPeakDb > -20.0f);

	// 4. Solo on Game (unmute Discord first) -> Discord silenced by Solo
	engine.setChannelMuted(discordCh->channelId(), false);
	engine.setChannelSolo(gameCh->channelId(), true);
	gameCh->pushAudioInterleaved(gameAudio.data(), kBlock);
	discordCh->pushAudioInterleaved(discordAudio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.125f, 2e-3f);

	// 5. Profile persistence & pinned channel reattachment
	engine.setChannelPinned(discordCh->channelId(), true);
	engine.setChannelGainDb(discordCh->channelId(), -10.0f);
	engine.markProcessEnded(discordMeta.pid);

	// Pinned channel remains offline in snapshots
	auto snaps = engine.getSnapshots();
	EXPECT(snaps.size() == 2);
	EXPECT(snaps[0].exeKey == "discord.exe");
	EXPECT(snaps[0].pinned);
	EXPECT(!snaps[0].active);

	// Re-export and import into a fresh MixerEngine
	const auto exported = engine.exportProfiles();
	EXPECT(exported.size() == 2);

	MixerEngine restored(48000);
	restored.importProfiles(exported);
	auto restoredSnaps = restored.getSnapshots();
	EXPECT(restoredSnaps.size() == 1); // Only pinned channel pre-populated offline
	EXPECT(restoredSnaps[0].exeKey == "discord.exe");
	EXPECT_NEAR(restoredSnaps[0].gainDb, -10.0f, 1e-3f);

	// New Discord PID reattaches to the pinned channel and preserves -10 dB gain
	discordMeta.pid = 9999;
	auto reattached = restored.upsertProcessChannel(discordMeta);
	EXPECT(reattached->active());
	EXPECT(reattached->pid() == 9999);
	EXPECT_NEAR(reattached->gainDb(), -10.0f, 1e-3f);
}

void testWhitelistMode()
{
	MixerEngine engine(48000);
	MixerConfig cfg = engine.config();
	cfg.autoIncludeNewApps = false; // Whitelist mode: new apps start muted
	engine.setConfig(cfg);

	ProcessMetadata meta;
	meta.pid = 777;
	meta.exeName = "Telegram.exe";
	meta.exeKey = "telegram.exe";
	meta.windowTitle = "Telegram";

	auto ch = engine.upsertProcessChannel(meta);
	EXPECT(ch->muted());
}

void testPerSceneOverridesAndSharedScenes()
{
	MixerEngine engine(48000);

	ProcessMetadata gameMeta;
	gameMeta.pid = 1001;
	gameMeta.exeName = "Game.exe";
	gameMeta.exeKey = "game.exe";
	gameMeta.windowTitle = "Game";

	ProcessMetadata musicMeta;
	musicMeta.pid = 2002;
	musicMeta.exeName = "Spotify.exe";
	musicMeta.exeKey = "spotify.exe";
	musicMeta.windowTitle = "Spotify";

	auto gameCh = engine.upsertProcessChannel(gameMeta);
	auto musicCh = engine.upsertProcessChannel(musicMeta);

	// Scene A & Scene B both use the shared profile by default
	engine.setActiveScene("scene-a-uuid", "Игра");
	EXPECT(!engine.isActiveSceneOverrideEnabled());
	engine.setChannelGainDb(gameCh->channelId(), -3.0f);
	engine.setChannelGainDb(musicCh->channelId(), -12.0f);

	// Switch to Scene B (also shared): levels remain identical
	engine.setActiveScene("scene-b-uuid", "Общение");
	EXPECT(!engine.isActiveSceneOverrideEnabled());
	EXPECT_NEAR(gameCh->gainDb(), -3.0f, 1e-3f);
	EXPECT_NEAR(musicCh->gainDb(), -12.0f, 1e-3f);

	// Switch to Scene C ("Пауза") and enable separate settings ONLY for Scene C
	engine.setActiveScene("scene-c-uuid", "Пауза");
	EXPECT(engine.setActiveSceneOverrideEnabled(true));
	EXPECT(engine.isActiveSceneOverrideEnabled());
	// Initial copy preserves current levels so audio does not jump abruptly
	EXPECT_NEAR(gameCh->gainDb(), -3.0f, 1e-3f);
	EXPECT_NEAR(musicCh->gainDb(), -12.0f, 1e-3f);

	// Modify levels only on Scene C: mute game, solo music at 0 dB
	engine.setChannelMuted(gameCh->channelId(), true);
	engine.setChannelGainDb(musicCh->channelId(), 0.0f);
	engine.setChannelSolo(musicCh->channelId(), true);
	EXPECT(gameCh->muted());
	EXPECT(musicCh->solo());
	EXPECT_NEAR(musicCh->gainDb(), 0.0f, 1e-3f);

	// Switch back to Scene A (shared): shared levels and solo state are untouched!
	engine.setActiveScene("scene-a-uuid", "Игра");
	EXPECT(!engine.isActiveSceneOverrideEnabled());
	EXPECT(!gameCh->muted());
	EXPECT(!musicCh->solo());
	EXPECT_NEAR(gameCh->gainDb(), -3.0f, 1e-3f);
	EXPECT_NEAR(musicCh->gainDb(), -12.0f, 1e-3f);

	// Change shared level on Scene B -> reflected on Scene A, NOT on Scene C
	engine.setActiveScene("scene-b-uuid", "Общение");
	engine.setChannelGainDb(gameCh->channelId(), -6.0f);

	engine.setActiveScene("scene-a-uuid", "Игра");
	EXPECT_NEAR(gameCh->gainDb(), -6.0f, 1e-3f);

	// Switch back to Scene C: its separate settings (including Solo!) are restored!
	engine.setActiveScene("scene-c-uuid", "Пауза");
	EXPECT(engine.isActiveSceneOverrideEnabled());
	EXPECT(gameCh->muted());
	EXPECT(musicCh->solo());
	EXPECT_NEAR(musicCh->gainDb(), 0.0f, 1e-3f);

	// Persistence roundtrip (shared + scene overrides, including Solo at 0 dB unmuted/unpinned)
	const auto sharedExport = engine.exportProfiles();
	const auto overridesExport = engine.exportSceneOverrides();
	EXPECT(overridesExport.size() == 1);
	EXPECT(overridesExport[0].sceneKey == "scene-c-uuid");

	MixerEngine restored(48000);
	restored.importProfiles(sharedExport);
	restored.importSceneOverrides(overridesExport);

	auto rGame = restored.upsertProcessChannel(gameMeta);
	auto rMusic = restored.upsertProcessChannel(musicMeta);

	restored.setActiveScene("scene-a-uuid", "Игра");
	EXPECT(!restored.isActiveSceneOverrideEnabled());
	EXPECT(!rGame->muted());
	EXPECT(!rMusic->solo());
	EXPECT_NEAR(rGame->gainDb(), -6.0f, 1e-3f);
	EXPECT_NEAR(rMusic->gainDb(), -12.0f, 1e-3f);

	restored.setActiveScene("scene-c-uuid", "Пауза");
	EXPECT(restored.isActiveSceneOverrideEnabled());
	EXPECT(rGame->muted());
	EXPECT(rMusic->solo());
	EXPECT_NEAR(rMusic->gainDb(), 0.0f, 1e-3f);

	// Disabling override on Scene C reverts it to shared settings (including clearing Solo)
	EXPECT(restored.setActiveSceneOverrideEnabled(false));
	EXPECT(!restored.isActiveSceneOverrideEnabled());
	EXPECT(!rGame->muted());
	EXPECT(!rMusic->solo());
	EXPECT_NEAR(rGame->gainDb(), -6.0f, 1e-3f);
	EXPECT_NEAR(rMusic->gainDb(), -12.0f, 1e-3f);
}

void testSmoothSceneTransitionFade()
{
	MixerEngine engine(48000);
	MixerConfig cfg = engine.config();
	cfg.softLimiterEnabled = false;
	engine.setConfig(cfg);

	ProcessMetadata meta;
	meta.pid = 5050;
	meta.exeName = "Game.exe";
	meta.exeKey = "game.exe";
	meta.windowTitle = "Game";

	auto ch = engine.upsertProcessChannel(meta);
	constexpr size_t kBlock = 480; // 10 ms @ 48 kHz
	std::vector<float> audio(kBlock * 2, 0.5f);
	std::vector<float> mixL(kBlock, 0.0f);
	std::vector<float> mixR(kBlock, 0.0f);

	// Establish unity gain on Scene A (shared)
	engine.setActiveScene("scene-a", "Game");
	ch->pushAudioInterleaved(audio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.5f, 1e-4f);

	// Configure Scene B with Game muted
	engine.setActiveScene("scene-b", "BRB");
	engine.setActiveSceneOverrideEnabled(true);
	engine.setChannelMuted(ch->channelId(), true);

	// Switch back to Scene A immediately (0 ms) and settle at 0.5
	engine.setActiveScene("scene-a", "Game", 0);
	ch->pushAudioInterleaved(audio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.5f, 1e-4f);

	// Now switch to Scene B with a 300 ms smooth fade (30 blocks of 10 ms)
	engine.setActiveScene("scene-b", "BRB", 300);

	// After 15 blocks (150 ms = midpoint of half-cosine S-curve), gain should be ~0.5x -> output ~0.25
	for (int b = 0; b < 15; ++b) {
		ch->pushAudioInterleaved(audio.data(), kBlock);
		engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	}
	EXPECT_NEAR(mixL[kBlock - 1], 0.25f, 1e-2f);

	// After remaining 15 blocks (total 300 ms), gain should reach 0.0 (muted)
	for (int b = 0; b < 15; ++b) {
		ch->pushAudioInterleaved(audio.data(), kBlock);
		engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	}
	EXPECT_NEAR(mixL[kBlock - 1], 0.0f, 1e-4f);

	// Fade back in to Scene A over 200 ms (20 blocks), then interrupt at 100 ms with manual slider change
	engine.setActiveScene("scene-a", "Game", 200);
	for (int b = 0; b < 10; ++b) {
		ch->pushAudioInterleaved(audio.data(), kBlock);
		engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	}
	EXPECT_NEAR(mixL[kBlock - 1], 0.25f, 1e-2f);

	// Manual gain adjustment cancels the ongoing scene fade and settles within 1 block (10 ms)
	engine.setChannelGainDb(ch->channelId(), 0.0f);
	ch->pushAudioInterleaved(audio.data(), kBlock);
	engine.mixBlock(mixL.data(), mixR.data(), kBlock);
	EXPECT_NEAR(mixL[kBlock - 1], 0.5f, 1e-4f);
}

void testIgnoredApps()
{
	MixerEngine engine(48000);

	ProcessMetadata gameMeta;
	gameMeta.pid = 1001;
	gameMeta.exeName = "Game.exe";
	gameMeta.exeKey = "game.exe";
	gameMeta.windowTitle = "Game";

	ProcessMetadata helperMeta;
	helperMeta.pid = 2002;
	helperMeta.exeName = "Helper.exe";
	helperMeta.exeKey = "helper.exe";
	helperMeta.windowTitle = "Background Helper";

	auto gameCh = engine.upsertProcessChannel(gameMeta);
	auto helperCh = engine.upsertProcessChannel(helperMeta);
	EXPECT(gameCh != nullptr && helperCh != nullptr);
	EXPECT(engine.getSnapshots().size() == 2);

	// Ignore Helper -> removed immediately from snapshots and blocked from re-appearing
	engine.ignoreApp("helper.exe", "Background Helper");
	EXPECT(engine.isAppIgnored("helper.exe"));
	EXPECT(!engine.isAppIgnored("game.exe"));
	EXPECT(engine.getSnapshots().size() == 1);
	EXPECT(engine.getSnapshots()[0].exeKey == "game.exe");
	EXPECT(engine.upsertProcessChannel(helperMeta) == nullptr);

	// Export / import persistence roundtrip
	const auto exportedIgnored = engine.listIgnoredApps();
	EXPECT(exportedIgnored.size() == 1);
	EXPECT(exportedIgnored[0].exeKey == "helper.exe");
	EXPECT(exportedIgnored[0].displayName == "Background Helper");

	MixerEngine restored(48000);
	restored.importIgnoredApps(exportedIgnored);
	EXPECT(restored.isAppIgnored("helper.exe"));
	EXPECT(restored.upsertProcessChannel(helperMeta) == nullptr);

	// Un-ignore -> app can be re-added and captured again
	restored.unignoreApp("helper.exe");
	EXPECT(!restored.isAppIgnored("helper.exe"));
	auto restoredHelper = restored.upsertProcessChannel(helperMeta);
	EXPECT(restoredHelper != nullptr);
	EXPECT(restored.getSnapshots().size() == 1);

	// clearIgnoredApps clears all entries
	restored.ignoreApp("helper.exe", "Background Helper");
	restored.ignoreApp("game.exe", "Game");
	EXPECT(restored.listIgnoredApps().size() == 2);
	restored.clearIgnoredApps();
	EXPECT(restored.listIgnoredApps().empty());
}

void testCopySceneProfilesAndPresets()
{
	MixerEngine engine(48000);

	ProcessMetadata gameMeta;
	gameMeta.pid = 1001;
	gameMeta.exeName = "Game.exe";
	gameMeta.exeKey = "game.exe";
	gameMeta.windowTitle = "Game";

	ProcessMetadata musicMeta;
	musicMeta.pid = 2002;
	musicMeta.exeName = "Spotify.exe";
	musicMeta.exeKey = "spotify.exe";
	musicMeta.windowTitle = "Spotify";

	auto gameCh = engine.upsertProcessChannel(gameMeta);
	auto musicCh = engine.upsertProcessChannel(musicMeta);

	// Shared profile: Game -4 dB, Spotify -15 dB
	engine.setActiveScene("scene-a", "Gaming");
	engine.setChannelGainDb(gameCh->channelId(), -4.0f);
	engine.setChannelGainDb(musicCh->channelId(), -15.0f);

	// Separate Scene B: Game muted, Spotify 0 dB + Solo
	engine.setActiveScene("scene-b", "BRB");
	engine.setActiveSceneOverrideEnabled(true);
	engine.setChannelMuted(gameCh->channelId(), true);
	engine.setChannelGainDb(musicCh->channelId(), 0.0f);
	engine.setChannelSolo(musicCh->channelId(), true);

	// Duplicate Scene B's audio settings into Scene C
	EXPECT(engine.copyProfileToScene("scene-b", "scene-c", "Ending"));
	engine.setActiveScene("scene-c", "Ending");
	EXPECT(engine.isActiveSceneOverrideEnabled());
	EXPECT(gameCh->muted());
	EXPECT(musicCh->solo());
	EXPECT_NEAR(musicCh->gainDb(), 0.0f, 1e-3f);

	// Copy Shared profile into active Scene C -> stays Separate, gets Shared values
	EXPECT(engine.copyProfileToScene("", "scene-c", "Ending"));
	EXPECT(engine.isActiveSceneOverrideEnabled());
	EXPECT(!gameCh->muted());
	EXPECT(!musicCh->solo());
	EXPECT_NEAR(gameCh->gainDb(), -4.0f, 1e-3f);
	EXPECT_NEAR(musicCh->gainDb(), -15.0f, 1e-3f);

	// Named quick presets: save BRB scene mix as "MusicOnly"
	engine.setActiveScene("scene-b", "BRB");
	engine.saveCurrentAsPreset("MusicOnly");
	const auto exportedPresets = engine.exportPresets();
	EXPECT(exportedPresets.size() == 1);
	EXPECT(exportedPresets[0].name == "MusicOnly");

	// Import presets into a fresh engine and apply onto Scene A
	MixerEngine restored(48000);
	restored.importPresets(exportedPresets);
	auto rGame = restored.upsertProcessChannel(gameMeta);
	auto rMusic = restored.upsertProcessChannel(musicMeta);
	restored.setActiveScene("scene-a", "Gaming");
	EXPECT(restored.applyPreset("MusicOnly"));
	EXPECT(rGame->muted());
	EXPECT(rMusic->solo());
	EXPECT_NEAR(rMusic->gainDb(), 0.0f, 1e-3f);

	EXPECT(restored.deletePreset("MusicOnly"));
	EXPECT(restored.exportPresets().empty());
}

void testExtendedBoostRange()
{
	MixerEngine engine(48000);

	ProcessMetadata meta;
	meta.pid = 7001;
	meta.exeName = "QuietApp.exe";
	meta.exeKey = "quietapp.exe";
	meta.windowTitle = "Quiet App";

	auto ch = engine.upsertProcessChannel(meta);
	EXPECT(ch != nullptr);

	// Default mode clamps at +12 dB
	EXPECT_NEAR(engine.maxGainDb(), kMaxDb, 1e-4f);
	engine.setChannelGainDb(ch->channelId(), 25.0f);
	EXPECT_NEAR(ch->gainDb(), kMaxDb, 1e-4f);

	// Enabling extended boost allows up to +30 dB
	MixerConfig cfg = engine.config();
	cfg.extendedBoostEnabled = true;
	engine.setConfig(cfg);
	EXPECT_NEAR(engine.maxGainDb(), kExtendedMaxDb, 1e-4f);
	engine.setChannelGainDb(ch->channelId(), 24.0f);
	EXPECT_NEAR(ch->gainDb(), 24.0f, 1e-4f);
	engine.setChannelGainDb(ch->channelId(), 40.0f);
	EXPECT_NEAR(ch->gainDb(), kExtendedMaxDb, 1e-4f);

	// Persistence preserves +30 dB when restored with extended boost enabled
	const auto saved = engine.exportProfiles();
	MixerEngine restored(48000);
	restored.importProfiles(saved);
	MixerConfig rCfg = restored.config();
	rCfg.extendedBoostEnabled = true;
	restored.setConfig(rCfg);
	auto rCh = restored.upsertProcessChannel(meta);
	EXPECT(rCh != nullptr);
	EXPECT_NEAR(rCh->gainDb(), kExtendedMaxDb, 1e-4f);

	// Disabling extended boost safely clamps live channels back to +12 dB
	rCfg.extendedBoostEnabled = false;
	restored.setConfig(rCfg);
	EXPECT_NEAR(rCh->gainDb(), kMaxDb, 1e-4f);
}

} // namespace

int main()
{
	testGainMath();
	testRingBuffer();
	testProcessTreeDeduplication();
	testMixerEngineMixingAndControls();
	testWhitelistMode();
	testPerSceneOverridesAndSharedScenes();
	testSmoothSceneTransitionFade();
	testIgnoredApps();
	testCopySceneProfilesAndPresets();
	testExtendedBoostRange();

	if (gFailures == 0) {
		std::cout << "All Desktop App Audio Mixer core tests PASSED.\n";
		return 0;
	}
	std::cerr << gFailures << " test assertion(s) FAILED.\n";
	return 1;
}

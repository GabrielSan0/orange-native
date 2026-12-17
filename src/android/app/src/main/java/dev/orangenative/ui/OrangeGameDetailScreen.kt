@file:OptIn(ExperimentalMaterial3Api::class)

package dev.orangenative.ui

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.SwitchDefaults
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.material3.TopAppBarDefaults
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import dev.orangenative.build.OrangeBuildManager
import info.cemu.cemu.common.ui.theme.OrangeColors
import info.cemu.cemu.games.GameIcon
import info.cemu.cemu.nativeinterface.NativeGameTitles.Game

private val MARIO_KART_8_IDS = setOf(
    0x000500001010EC00L, // USA
    0x000500001010ED00L, // EUR
    0x000500001010EB00L, // JPN
)

/**
 * Peanuts-Native-inspired per-game page:
 * 1. Inspect Orange Pack status (AOT ARM64 functions + SPIR-V shaders + Vulkan PSOs + GPU driver)
 * 2. Tap BUILD -> watch live multi-stage orange progress bar
 * 3. Tap PLAY -> launch cleanly with precompiled ARM64 & Vulkan caches
 * 4. Quick links to Controllers, GPU Driver / Game Profile, Graphic Packs & Title Details
 */
@Composable
fun OrangeGameDetailScreen(
    game: Game,
    navigateBack: () -> Unit,
    onPlayGame: (Game) -> Unit,
    onEditProfile: (Game) -> Unit,
    onEditControllers: (Game) -> Unit,
    onOpenGraphicPacks: () -> Unit,
    onOpenTitleInfo: (Game) -> Unit,
) {
    val context = LocalContext.current
    val buildState by OrangeBuildManager.buildState.collectAsStateWithLifecycle()
    val packMap by OrangeBuildManager.packMap.collectAsStateWithLifecycle()
    val packInfo = packMap[game.titleId]

    var enableAotCpu by rememberSaveable { mutableStateOf(true) }
    var enableAotShaders by rememberSaveable { mutableStateOf(true) }

    val isThisBuilding = buildState.isRunning && buildState.titleId == game.titleId
    val isBuilt = packInfo?.isReady == true
    val isMk8 = game.titleId in MARIO_KART_8_IDS

    LaunchedEffect(game.titleId) {
        OrangeBuildManager.refreshPackInfo(game.titleId)
    }

    OrangeBackdrop {
        Scaffold(
            containerColor = Color.Transparent,
            topBar = {
                TopAppBar(
                    title = { Text(game.name ?: "Wii U Title", fontWeight = FontWeight.Bold) },
                    navigationIcon = {
                        TextButton(onClick = navigateBack) {
                            Text("← Back", color = OrangeColors.OrangePrimary, fontWeight = FontWeight.Bold)
                        }
                    },
                    colors = TopAppBarDefaults.topAppBarColors(containerColor = Color.Transparent),
                )
            },
        ) { innerPadding ->
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(innerPadding)
                    .verticalScroll(rememberScrollState())
                    .padding(horizontal = 16.dp, vertical = 8.dp),
                verticalArrangement = Arrangement.spacedBy(14.dp),
            ) {
                // Hero header card
                Card(
                    shape = RoundedCornerShape(20.dp),
                    colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.94f)),
                    border = BorderStroke(1.dp, MaterialTheme.colorScheme.outline.copy(alpha = 0.5f)),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Row(
                        modifier = Modifier.padding(16.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        GameIcon(
                            game = game,
                            modifier = Modifier
                                .size(92.dp)
                                .clip(RoundedCornerShape(16.dp)),
                        )
                        Spacer(modifier = Modifier.width(16.dp))
                        Column(modifier = Modifier.weight(1f)) {
                            Text(
                                text = game.name ?: "Unknown Title",
                                style = MaterialTheme.typography.titleLarge,
                                fontWeight = FontWeight.ExtraBold,
                            )
                            Spacer(modifier = Modifier.height(4.dp))
                            Text(
                                text = "Title ID: ${"%016X".format(game.titleId)} · v${game.version}",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            Spacer(modifier = Modifier.height(8.dp))
                            Surface(
                                shape = RoundedCornerShape(10.dp),
                                color = if (isBuilt) OrangeColors.LeafGreen else OrangeColors.OrangePrimary,
                            ) {
                                Text(
                                    text = if (isBuilt) "ORANGE PACK READY" else "BUILD RECOMMENDED",
                                    color = Color.White,
                                    fontSize = 11.sp,
                                    fontWeight = FontWeight.ExtraBold,
                                    modifier = Modifier.padding(horizontal = 10.dp, vertical = 4.dp),
                                )
                            }
                        }
                    }
                }

                // Special Mario Kart 8 optimization profile banner
                if (isMk8) {
                    Card(
                        shape = RoundedCornerShape(16.dp),
                        colors = CardDefaults.cardColors(containerColor = OrangeColors.OrangePrimary.copy(alpha = 0.14f)),
                        border = BorderStroke(1.dp, OrangeColors.OrangePrimary.copy(alpha = 0.65f)),
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Column(modifier = Modifier.padding(14.dp)) {
                            Text(
                                text = "Mario Kart 8 Profile Active",
                                fontWeight = FontWeight.ExtraBold,
                                color = OrangeColors.OrangePrimary,
                            )
                            Spacer(modifier = Modifier.height(4.dp))
                            Text(
                                text = "Includes FFL Mii NaN patch, H.264 MKTV support, and Adreno Turnip Vulkan 1.3 tuning. Make sure your legal mlc01/sys/title/0005001b/ Mii data is installed for Mii heads.",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurface,
                            )
                        }
                    }
                }

                // Live Build Progress Card (Peanuts-style)
                if (isThisBuilding) {
                    val animatedProg by animateFloatAsState(targetValue = buildState.overallProgress, label = "detailProg")
                    Card(
                        shape = RoundedCornerShape(20.dp),
                        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.96f)),
                        border = BorderStroke(2.dp, OrangeColors.OrangePrimary),
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Column(modifier = Modifier.padding(18.dp)) {
                            Row(
                                modifier = Modifier.fillMaxWidth(),
                                horizontalArrangement = Arrangement.SpaceBetween,
                                verticalAlignment = Alignment.CenterVertically,
                            ) {
                                Text(
                                    text = "Building Orange Pack...",
                                    style = MaterialTheme.typography.titleMedium,
                                    fontWeight = FontWeight.ExtraBold,
                                    color = OrangeColors.OrangePrimary,
                                )
                                Text(
                                    text = "${(animatedProg * 100).toInt()}%",
                                    style = MaterialTheme.typography.titleMedium,
                                    fontWeight = FontWeight.ExtraBold,
                                    color = MaterialTheme.colorScheme.onSurface,
                                )
                            }
                            Spacer(modifier = Modifier.height(10.dp))
                            LinearProgressIndicator(
                                progress = { animatedProg },
                                color = OrangeColors.OrangePrimary,
                                trackColor = OrangeColors.OrangePrimary.copy(alpha = 0.2f),
                                modifier = Modifier
                                    .fillMaxWidth()
                                    .height(10.dp)
                                    .clip(RoundedCornerShape(5.dp)),
                            )
                            Spacer(modifier = Modifier.height(10.dp))
                            Text(
                                text = "Stage ${buildState.stage}/${buildState.totalStages}: ${buildState.statusMessage}",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                            Spacer(modifier = Modifier.height(12.dp))
                            OutlinedButton(
                                onClick = OrangeBuildManager::cancelBuild,
                                shape = RoundedCornerShape(12.dp),
                                border = BorderStroke(1.dp, OrangeColors.DangerRed),
                                modifier = Modifier.fillMaxWidth(),
                            ) {
                                Text("Cancel Build", color = OrangeColors.DangerRed, fontWeight = FontWeight.Bold)
                            }
                        }
                    }
                }

                // Error notice if last build failed
                if (!isThisBuilding && packInfo?.isFailed == true && packInfo.lastError.isNotBlank()) {
                    Card(
                        shape = RoundedCornerShape(14.dp),
                        colors = CardDefaults.cardColors(containerColor = OrangeColors.DangerRed.copy(alpha = 0.14f)),
                        border = BorderStroke(1.dp, OrangeColors.DangerRed),
                        modifier = Modifier.fillMaxWidth(),
                    ) {
                        Text(
                            text = "Last build failed: ${packInfo.lastError}",
                            color = MaterialTheme.colorScheme.onSurface,
                            style = MaterialTheme.typography.bodySmall,
                            modifier = Modifier.padding(14.dp),
                        )
                    }
                }

                // Primary Actions: BUILD -> PLAY
                if (!isThisBuilding) {
                    if (isBuilt) {
                        Button(
                            onClick = { onPlayGame(game) },
                            colors = ButtonDefaults.buttonColors(containerColor = OrangeColors.LeafGreen),
                            shape = RoundedCornerShape(16.dp),
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(56.dp),
                        ) {
                            Text("PLAY (ORANGE AOT READY)", fontSize = 16.sp, fontWeight = FontWeight.ExtraBold, color = Color.White)
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.spacedBy(10.dp),
                        ) {
                            OutlinedButton(
                                onClick = {
                                    OrangeBuildManager.startBuild(
                                        context = context,
                                        titleId = game.titleId,
                                        gameName = game.name ?: "Wii U Title",
                                        launchPath = game.path,
                                        enableAotCpu = enableAotCpu,
                                        enableAotShaders = enableAotShaders,
                                    )
                                },
                                enabled = !buildState.isRunning,
                                shape = RoundedCornerShape(14.dp),
                                border = BorderStroke(1.dp, OrangeColors.OrangePrimary),
                                modifier = Modifier.weight(1f),
                            ) {
                                Text("Rebuild Pack", color = OrangeColors.OrangePrimary, fontWeight = FontWeight.Bold)
                            }
                            OutlinedButton(
                                onClick = { OrangeBuildManager.deletePack(game.titleId) },
                                shape = RoundedCornerShape(14.dp),
                                modifier = Modifier.weight(1f),
                            ) {
                                Text("Clear Pack", fontWeight = FontWeight.Bold)
                            }
                        }
                    } else {
                        Button(
                            onClick = {
                                OrangeBuildManager.startBuild(
                                    context = context,
                                    titleId = game.titleId,
                                    gameName = game.name ?: "Wii U Title",
                                    launchPath = game.path,
                                    enableAotCpu = enableAotCpu,
                                    enableAotShaders = enableAotShaders,
                                )
                            },
                            enabled = !buildState.isRunning,
                            colors = ButtonDefaults.buttonColors(containerColor = OrangeColors.OrangePrimary),
                            shape = RoundedCornerShape(16.dp),
                            modifier = Modifier
                                .fillMaxWidth()
                                .height(56.dp),
                        ) {
                            Text("BUILD ORANGE PACK", fontSize = 16.sp, fontWeight = FontWeight.ExtraBold, color = Color.White)
                        }
                        OutlinedButton(
                            onClick = { onPlayGame(game) },
                            shape = RoundedCornerShape(14.dp),
                            modifier = Modifier.fillMaxWidth(),
                        ) {
                            Text("Play directly (without AOT Build)", fontWeight = FontWeight.SemiBold)
                        }
                    }
                }

                // Orange Pack Stats & Build Toggles Card
                Card(
                    shape = RoundedCornerShape(18.dp),
                    colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.94f)),
                    border = BorderStroke(1.dp, MaterialTheme.colorScheme.outline.copy(alpha = 0.45f)),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(modifier = Modifier.padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                        Text("Orange AOT Build Pipeline", fontWeight = FontWeight.ExtraBold, color = OrangeColors.OrangePrimary)
                        if (packInfo != null && packInfo.isReady) {
                            val mb = packInfo.aotCpuCodeBytes / (1024.0 * 1024.0)
                            val kb = packInfo.vkDriverCacheBytes / 1024.0
                            Text(
                                text = "ARM64 AOT: ${packInfo.aotCpuFunctions} functions (${"%.1f".format(mb)} MB)\n" +
                                    "Shaders: ${packInfo.spirvShaders} SPIR-V · ${packInfo.vkPipelines} Vulkan PSOs\n" +
                                    "GPU Driver: ${packInfo.gpuDriverName.ifBlank { "System Vulkan" }} (${"%.0f".format(kb)} KB cache)",
                                style = MaterialTheme.typography.bodySmall,
                                color = MaterialTheme.colorScheme.onSurfaceVariant,
                            )
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Precompile PowerPC → ARM64 (AOT)", fontWeight = FontWeight.SemiBold)
                                Text(
                                    "Compiles RPX functions into a relocatable native ARM64 cache",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                            Switch(
                                checked = enableAotCpu,
                                onCheckedChange = { enableAotCpu = it },
                                colors = SwitchDefaults.colors(checkedTrackColor = OrangeColors.OrangePrimary),
                            )
                        }
                        Row(
                            modifier = Modifier.fillMaxWidth(),
                            horizontalArrangement = Arrangement.SpaceBetween,
                            verticalAlignment = Alignment.CenterVertically,
                        ) {
                            Column(modifier = Modifier.weight(1f)) {
                                Text("Prewarm SPIR-V & Vulkan PSOs", fontWeight = FontWeight.SemiBold)
                                Text(
                                    "Builds driver shader cache headlessly before launching",
                                    style = MaterialTheme.typography.bodySmall,
                                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                                )
                            }
                            Switch(
                                checked = enableAotShaders,
                                onCheckedChange = { enableAotShaders = it },
                                colors = SwitchDefaults.colors(checkedTrackColor = OrangeColors.OrangePrimary),
                            )
                        }
                    }
                }

                // Quick configuration rows (Controllers, Turnip Driver / Profile, Graphic Packs, Info)
                Card(
                    shape = RoundedCornerShape(18.dp),
                    colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.94f)),
                    border = BorderStroke(1.dp, MaterialTheme.colorScheme.outline.copy(alpha = 0.45f)),
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Column(modifier = Modifier.padding(vertical = 4.dp)) {
                        ConfigRow("Controllers & GamePad Mapping", "Configure physical controllers, touch overlay & motion") {
                            onEditControllers(game)
                        }
                        ConfigRow("Game Profile & GPU Driver (Turnip)", "Select Turnip/System driver, FSR/GSR, FrameGen & GamePad crop") {
                            onEditProfile(game)
                        }
                        ConfigRow("Graphic Packs & Mods", "Resolution, FPS++, aspect ratio & community packs") {
                            onOpenGraphicPacks()
                        }
                        ConfigRow("Title Information", "Paths, region, playtime & version details") {
                            onOpenTitleInfo(game)
                        }
                    }
                }

                Spacer(modifier = Modifier.height(16.dp))
            }
        }
    }
}

@Composable
private fun ConfigRow(
    title: String,
    subtitle: String,
    onClick: () -> Unit,
) {
    Row(
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick)
            .padding(horizontal = 16.dp, vertical = 14.dp),
        horizontalArrangement = Arrangement.SpaceBetween,
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Column(modifier = Modifier.weight(1f)) {
            Text(title, fontWeight = FontWeight.Bold, color = MaterialTheme.colorScheme.onSurface)
            Text(subtitle, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
        Text("›", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = OrangeColors.OrangePrimary)
    }
}

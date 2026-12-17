@file:OptIn(ExperimentalMaterial3Api::class)

package dev.orangenative.ui

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.grid.GridCells
import androidx.compose.foundation.lazy.grid.LazyVerticalGrid
import androidx.compose.foundation.lazy.grid.items
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.OutlinedTextFieldDefaults
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.viewmodel.compose.viewModel
import dev.orangenative.bridge.NativeOrangeAot
import dev.orangenative.pack.OrangeBuildManager
import info.cemu.cemu.common.ui.theme.OrangeColors
import info.cemu.cemu.games.GameIcon
import info.cemu.cemu.games.list.GamesListViewModel
import info.cemu.cemu.nativeinterface.NativeGameTitles.Game

/**
 * Peanuts-Native-inspired Orange Native Home Screen:
 * - Orange citrus identity & floating oranges backdrop
 * - Cover-art grid showing each Wii U game's Orange Pack build status
 * - Live orange build progress strip on building cards
 * - One-tap shortcuts for Controllers, Graphic Packs, Title Manager & Settings (Turnip / keys / mlc01)
 */
@Composable
fun OrangeLibraryScreen(
    gamesListViewModel: GamesListViewModel = viewModel(),
    openGamePage: (Game) -> Unit,
    goToSettings: () -> Unit,
    goToTitleManager: () -> Unit,
    goToGraphicPacks: () -> Unit,
    goToAbout: () -> Unit,
) {
    val games by gamesListViewModel.games.collectAsStateWithLifecycle()
    val searchQuery by gamesListViewModel.filterText.collectAsStateWithLifecycle()
    val buildState by OrangeBuildManager.buildState.collectAsStateWithLifecycle()
    val packMap by OrangeBuildManager.packMap.collectAsStateWithLifecycle()

    LaunchedEffect(games) {
        if (games.isNotEmpty()) {
            OrangeBuildManager.refreshAll(games.map { it.titleId })
        }
    }

    OrangeBackdrop {
        Scaffold(
            containerColor = Color.Transparent,
            topBar = {
                OrangeTopBar(
                    searchQuery = searchQuery,
                    onSearchChange = gamesListViewModel::setFilterText,
                    onRefresh = gamesListViewModel::refreshGames,
                    onTitleManager = goToTitleManager,
                    onGraphicPacks = goToGraphicPacks,
                    onSettings = goToSettings,
                    onAbout = goToAbout,
                )
            },
        ) { innerPadding ->
            Column(
                modifier = Modifier
                    .fillMaxSize()
                    .padding(innerPadding)
                    .padding(horizontal = 16.dp),
            ) {
                if (buildState.isRunning) {
                    ActiveBuildBanner(
                        state = buildState,
                        onCancel = OrangeBuildManager::cancelBuild,
                    )
                    Spacer(modifier = Modifier.height(12.dp))
                }

                if (games.isEmpty()) {
                    EmptyLibraryCard(
                        onOpenSettings = goToSettings,
                        onRefresh = gamesListViewModel::refreshGames,
                    )
                } else {
                    LazyVerticalGrid(
                        columns = GridCells.Adaptive(minSize = 156.dp),
                        contentPadding = PaddingValues(top = 6.dp, bottom = 24.dp),
                        horizontalArrangement = Arrangement.spacedBy(12.dp),
                        verticalArrangement = Arrangement.spacedBy(12.dp),
                        modifier = Modifier.fillMaxSize(),
                    ) {
                        items(games, key = { it.titleId }) { game ->
                            val packInfo = packMap[game.titleId]
                            val isThisBuilding = buildState.isRunning && buildState.titleId == game.titleId
                            OrangeGameCoverCard(
                                game = game,
                                packInfo = packInfo,
                                isBuilding = isThisBuilding,
                                buildProgress = if (isThisBuilding) buildState.overallProgress else 0f,
                                onClick = { openGamePage(game) },
                            )
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun OrangeTopBar(
    searchQuery: String,
    onSearchChange: (String) -> Unit,
    onRefresh: () -> Unit,
    onTitleManager: () -> Unit,
    onGraphicPacks: () -> Unit,
    onSettings: () -> Unit,
    onAbout: () -> Unit,
) {
    Column(
        modifier = Modifier
            .fillMaxWidth()
            .padding(horizontal = 16.dp, vertical = 12.dp),
    ) {
        Row(
            modifier = Modifier.fillMaxWidth(),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.SpaceBetween,
        ) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(
                    modifier = Modifier
                        .size(34.dp)
                        .clip(CircleShape)
                        .background(
                            Brush.linearGradient(
                                listOf(OrangeColors.OrangeBright, OrangeColors.OrangeDeep),
                            ),
                        ),
                    contentAlignment = Alignment.Center,
                ) {
                    Text(
                        text = "O",
                        color = Color.White,
                        fontWeight = FontWeight.ExtraBold,
                        fontSize = 18.sp,
                    )
                }
                Spacer(modifier = Modifier.width(10.dp))
                Column {
                    Text(
                        text = "Orange Native",
                        style = MaterialTheme.typography.titleLarge,
                        fontWeight = FontWeight.ExtraBold,
                        color = MaterialTheme.colorScheme.onBackground,
                    )
                    Text(
                        text = "Wii U AOT · Android 11–16",
                        style = MaterialTheme.typography.labelSmall,
                        color = OrangeColors.OrangePrimary,
                        fontWeight = FontWeight.SemiBold,
                    )
                }
            }

            Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
                TopPillButton("Packs", onGraphicPacks)
                TopPillButton("Títulos", onTitleManager)
                TopPillButton("Actualizar", onRefresh)
                TopPillButton("Ajustes", onSettings, highlighted = true)
            }
        }

        Spacer(modifier = Modifier.height(10.dp))

        OutlinedTextField(
            value = searchQuery,
            onValueChange = onSearchChange,
            placeholder = { Text("Buscar juegos de Wii U (ej. Mario Kart 8)...") },
            singleLine = true,
            shape = RoundedCornerShape(14.dp),
            colors = OutlinedTextFieldDefaults.colors(
                focusedBorderColor = OrangeColors.OrangePrimary,
                unfocusedBorderColor = MaterialTheme.colorScheme.outline.copy(alpha = 0.6f),
                focusedContainerColor = MaterialTheme.colorScheme.surface.copy(alpha = 0.92f),
                unfocusedContainerColor = MaterialTheme.colorScheme.surface.copy(alpha = 0.85f),
            ),
            modifier = Modifier.fillMaxWidth(),
        )
    }
}

@Composable
private fun TopPillButton(
    label: String,
    onClick: () -> Unit,
    highlighted: Boolean = false,
) {
    Surface(
        shape = RoundedCornerShape(12.dp),
        color = if (highlighted) OrangeColors.OrangePrimary else MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.9f),
        border = if (highlighted) null else BorderStroke(1.dp, MaterialTheme.colorScheme.outline.copy(alpha = 0.5f)),
        modifier = Modifier.clickable(onClick = onClick),
    ) {
        Text(
            text = label,
            color = if (highlighted) Color.White else MaterialTheme.colorScheme.onSurface,
            fontSize = 12.sp,
            fontWeight = FontWeight.Bold,
            modifier = Modifier.padding(horizontal = 10.dp, vertical = 7.dp),
        )
    }
}

@Composable
private fun ActiveBuildBanner(
    state: OrangeBuildManager.ActiveBuildState,
    onCancel: () -> Unit,
) {
    val animatedProgress by animateFloatAsState(targetValue = state.overallProgress, label = "bannerBuildProg")
    Card(
        shape = RoundedCornerShape(16.dp),
        colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.95f)),
        border = BorderStroke(1.5.dp, OrangeColors.OrangePrimary),
        modifier = Modifier.fillMaxWidth(),
    ) {
        Column(modifier = Modifier.padding(14.dp)) {
            Row(
                modifier = Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.SpaceBetween,
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Column(modifier = Modifier.weight(1f)) {
                    Text(
                        text = "Compilando ${state.gameName}  (${(animatedProgress * 100).toInt()}%)",
                        fontWeight = FontWeight.Bold,
                        color = MaterialTheme.colorScheme.onSurface,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                    Text(
                        text = "[${state.stage}/${state.totalStages}] ${state.statusMessage}",
                        style = MaterialTheme.typography.bodySmall,
                        color = MaterialTheme.colorScheme.onSurfaceVariant,
                        maxLines = 1,
                        overflow = TextOverflow.Ellipsis,
                    )
                }
                TextButton(onClick = onCancel) {
                    Text("Cancelar", color = OrangeColors.DangerRed, fontWeight = FontWeight.Bold)
                }
            }
            Spacer(modifier = Modifier.height(8.dp))
            LinearProgressIndicator(
                progress = { animatedProgress },
                color = OrangeColors.OrangePrimary,
                trackColor = OrangeColors.OrangePrimary.copy(alpha = 0.2f),
                modifier = Modifier
                    .fillMaxWidth()
                    .height(7.dp)
                    .clip(RoundedCornerShape(4.dp)),
            )
        }
    }
}

@Composable
private fun OrangeGameCoverCard(
    game: Game,
    packInfo: NativeOrangeAot.PackInfo?,
    isBuilding: Boolean,
    buildProgress: Float,
    onClick: () -> Unit,
) {
    val isBuilt = packInfo?.isReady == true
    val animatedProg by animateFloatAsState(targetValue = buildProgress, label = "cardBuildProg")

    Card(
        shape = RoundedCornerShape(18.dp),
        colors = CardDefaults.cardColors(
            containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.94f),
        ),
        border = BorderStroke(
            width = if (isBuilding) 2.dp else 1.dp,
            color = when {
                isBuilding -> OrangeColors.OrangePrimary
                isBuilt -> OrangeColors.LeafGreen.copy(alpha = 0.7f)
                else -> MaterialTheme.colorScheme.outline.copy(alpha = 0.45f)
            },
        ),
        modifier = Modifier
            .fillMaxWidth()
            .clickable(onClick = onClick),
    ) {
        Column {
            Box(
                modifier = Modifier
                    .fillMaxWidth()
                    .aspectRatio(1.15f)
                    .background(MaterialTheme.colorScheme.surface),
                contentAlignment = Alignment.Center,
            ) {
                GameIcon(
                    game = game,
                    modifier = Modifier
                        .size(104.dp)
                        .clip(RoundedCornerShape(16.dp)),
                )

                // Top-right Peanuts-style status pill
                Surface(
                    shape = RoundedCornerShape(10.dp),
                    color = when {
                        isBuilding -> OrangeColors.OrangePrimary
                        isBuilt -> OrangeColors.LeafGreen
                        else -> Color(0xCC2A1A0E)
                    },
                    modifier = Modifier
                        .align(Alignment.TopEnd)
                        .padding(8.dp),
                ) {
                    Text(
                        text = when {
                            isBuilding -> "BUILD ${(animatedProg * 100).toInt()}%"
                            isBuilt -> "LISTO · AOT"
                            else -> "TOCA PARA BUILD"
                        },
                        color = Color.White,
                        fontSize = 10.sp,
                        fontWeight = FontWeight.ExtraBold,
                        modifier = Modifier.padding(horizontal = 8.dp, vertical = 4.dp),
                    )
                }

                // Bottom 6dp rounded orange progress strip (Peanuts Strip.card style)
                if (isBuilding) {
                    LinearProgressIndicator(
                        progress = { animatedProg },
                        color = OrangeColors.OrangePrimary,
                        trackColor = Color.Black.copy(alpha = 0.35f),
                        modifier = Modifier
                            .align(Alignment.BottomCenter)
                            .fillMaxWidth()
                            .padding(horizontal = 8.dp, vertical = 6.dp)
                            .height(6.dp)
                            .clip(RoundedCornerShape(3.dp)),
                    )
                }
            }

            Column(modifier = Modifier.padding(horizontal = 12.dp, vertical = 10.dp)) {
                Text(
                    text = game.name ?: "Unknown Title",
                    style = MaterialTheme.typography.titleSmall,
                    fontWeight = FontWeight.Bold,
                    maxLines = 2,
                    overflow = TextOverflow.Ellipsis,
                    color = MaterialTheme.colorScheme.onSurface,
                )
                Spacer(modifier = Modifier.height(3.dp))
                Text(
                    text = if (isBuilt && packInfo != null) {
                        "v${game.version} · ${packInfo.aotCpuFunctions} AOT fns · ${packInfo.vkPipelines} PSOs"
                    } else {
                        "v${game.version} · ${"%016X".format(game.titleId)}"
                    },
                    style = MaterialTheme.typography.labelSmall,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                    maxLines = 1,
                    overflow = TextOverflow.Ellipsis,
                )
            }
        }
    }
}

@Composable
private fun EmptyLibraryCard(
    onOpenSettings: () -> Unit,
    onRefresh: () -> Unit,
) {
    Box(
        modifier = Modifier.fillMaxSize(),
        contentAlignment = Alignment.Center,
    ) {
        Card(
            shape = RoundedCornerShape(22.dp),
            colors = CardDefaults.cardColors(containerColor = MaterialTheme.colorScheme.surfaceVariant.copy(alpha = 0.94f)),
            border = BorderStroke(1.5.dp, OrangeColors.OrangePrimary.copy(alpha = 0.6f)),
            modifier = Modifier
                .fillMaxWidth()
                .padding(16.dp),
        ) {
            Column(
                horizontalAlignment = Alignment.CenterHorizontally,
                modifier = Modifier.padding(24.dp),
            ) {
                Text(
                    text = "Bienvenido a Orange Native",
                    style = MaterialTheme.typography.headlineSmall,
                    fontWeight = FontWeight.ExtraBold,
                    color = OrangeColors.OrangePrimary,
                )
                Spacer(modifier = Modifier.height(8.dp))
                Text(
                    text = "Agrega tu carpeta de juegos legales de Wii U (.wua, carpetas NUS o code/content/meta), toca un juego, dale a Build y juega súper fluido en Android.",
                    style = MaterialTheme.typography.bodyMedium,
                    color = MaterialTheme.colorScheme.onSurfaceVariant,
                )
                Spacer(modifier = Modifier.height(18.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                    Button(
                        onClick = onOpenSettings,
                        colors = ButtonDefaults.buttonColors(containerColor = OrangeColors.OrangePrimary),
                        shape = RoundedCornerShape(14.dp),
                    ) {
                        Text("Agregar carpeta de juegos", fontWeight = FontWeight.Bold, color = Color.White)
                    }
                    TextButton(onClick = onRefresh) {
                        Text("Actualizar", color = OrangeColors.OrangePrimary, fontWeight = FontWeight.Bold)
                    }
                }
            }
        }
    }
}

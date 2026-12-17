package dev.orangenative.ui

import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import info.cemu.cemu.common.ui.theme.OrangeColors
import kotlin.math.PI
import kotlin.math.cos
import kotlin.math.sin

private data class FloatingOrange(
    val xFrac: Float,
    val yFrac: Float,
    val radiusDp: Float,
    val phase: Float,
    val speed: Float,
    val alpha: Float,
)

/**
 * Animated floating oranges backdrop inspired by Peanuts Native / Banana Native's signature background,
 * reimagined in Orange Native's warm citrus palette.
 */
@Composable
fun OrangeBackdrop(
    modifier: Modifier = Modifier,
    content: @Composable () -> Unit,
) {
    val bgTop = MaterialTheme.colorScheme.background
    val bgBottom = MaterialTheme.colorScheme.surface
    val oranges = remember {
        listOf(
            FloatingOrange(0.10f, 0.16f, 34f, 0.0f, 1.0f, 0.14f),
            FloatingOrange(0.84f, 0.12f, 44f, 1.2f, 0.8f, 0.12f),
            FloatingOrange(0.28f, 0.48f, 26f, 2.5f, 1.3f, 0.10f),
            FloatingOrange(0.76f, 0.56f, 38f, 3.8f, 0.9f, 0.13f),
            FloatingOrange(0.16f, 0.84f, 40f, 5.0f, 1.1f, 0.12f),
            FloatingOrange(0.88f, 0.86f, 28f, 0.7f, 1.2f, 0.11f),
        )
    }

    val transition = rememberInfiniteTransition(label = "orangeBackdrop")
    val tick by transition.animateFloat(
        initialValue = 0f,
        targetValue = (2.0 * PI).toFloat(),
        animationSpec = infiniteRepeatable(
            animation = tween(durationMillis = 14000, easing = LinearEasing),
            repeatMode = RepeatMode.Restart,
        ),
        label = "orangeDrift",
    )

    Box(
        modifier = modifier
            .fillMaxSize()
            .background(Brush.verticalGradient(listOf(bgTop, bgBottom))),
    ) {
        Canvas(modifier = Modifier.fillMaxSize()) {
            for (o in oranges) {
                val r = o.radiusDp * density
                val cx = size.width * o.xFrac + sin(tick * o.speed + o.phase) * r * 0.45f
                val cy = size.height * o.yFrac + cos(tick * o.speed + o.phase) * r * 0.35f

                // Soft orange citrus circle
                drawCircle(
                    color = OrangeColors.OrangePrimary.copy(alpha = o.alpha),
                    radius = r,
                    center = Offset(cx, cy),
                )
                // Inner bright highlight
                drawCircle(
                    color = OrangeColors.OrangeBright.copy(alpha = o.alpha * 0.7f),
                    radius = r * 0.62f,
                    center = Offset(cx - r * 0.14f, cy - r * 0.14f),
                )
                // Stylized citrus leaf on top
                val leaf = Path().apply {
                    moveTo(cx + r * 0.05f, cy - r * 0.92f)
                    quadraticTo(cx + r * 0.55f, cy - r * 1.45f, cx + r * 0.78f, cy - r * 0.95f)
                    quadraticTo(cx + r * 0.40f, cy - r * 0.72f, cx + r * 0.05f, cy - r * 0.92f)
                    close()
                }
                drawPath(leaf, color = OrangeColors.LeafGreen.copy(alpha = o.alpha * 1.25f))
            }
        }
        content()
    }
}

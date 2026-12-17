package info.cemu.cemu.common.ui.theme

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

// Orange Native signature citrus palette (replacing Banana/Peanuts yellow with vibrant Orange)
object OrangeColors {
    val OrangePrimary = Color(0xFFFF7A00)
    val OrangeDeep = Color(0xFFE85D04)
    val OrangeBright = Color(0xFFFF9F1C)
    val OrangeSoft = Color(0xFFFFB76B)
    val LeafGreen = Color(0xFF2E9E5B)
    val LeafGreenDark = Color(0xFF1F7A43)
    val DangerRed = Color(0xFFE53935)

    // Warm dark surfaces
    val DarkBg = Color(0xFF14100C)
    val DarkSurface = Color(0xFF1E1711)
    val DarkCard = Color(0xFF281F17)
    val DarkOutline = Color(0xFF473729)
    val DarkText = Color(0xFFFFF4EA)
    val DarkTextSecondary = Color(0xFFCBB6A3)

    // Warm cream light surfaces
    val LightBg = Color(0xFFFFF8F1)
    val LightSurface = Color(0xFFFFF2E4)
    val LightCard = Color(0xFFFFFFFF)
    val LightOutline = Color(0xFFE5CDB8)
    val LightText = Color(0xFF23180F)
    val LightTextSecondary = Color(0xFF6B5340)
}

private val OrangeDarkColorScheme = darkColorScheme(
    primary = OrangeColors.OrangePrimary,
    onPrimary = Color(0xFF1A0D00),
    primaryContainer = Color(0xFF4D2400),
    onPrimaryContainer = Color(0xFFFFDCC2),
    secondary = OrangeColors.OrangeBright,
    onSecondary = Color(0xFF261400),
    secondaryContainer = Color(0xFF3E260F),
    onSecondaryContainer = Color(0xFFFFE0BF),
    tertiary = OrangeColors.LeafGreen,
    onTertiary = Color(0xFF04210F),
    tertiaryContainer = Color(0xFF123C22),
    onTertiaryContainer = Color(0xFFA7F3C3),
    background = OrangeColors.DarkBg,
    onBackground = OrangeColors.DarkText,
    surface = OrangeColors.DarkSurface,
    onSurface = OrangeColors.DarkText,
    surfaceVariant = OrangeColors.DarkCard,
    onSurfaceVariant = OrangeColors.DarkTextSecondary,
    outline = OrangeColors.DarkOutline,
    error = OrangeColors.DangerRed,
    onError = Color.White,
)

private val OrangeLightColorScheme = lightColorScheme(
    primary = OrangeColors.OrangeDeep,
    onPrimary = Color.White,
    primaryContainer = Color(0xFFFFE1C6),
    onPrimaryContainer = Color(0xFF361400),
    secondary = OrangeColors.OrangePrimary,
    onSecondary = Color.White,
    secondaryContainer = Color(0xFFFFEBD6),
    onSecondaryContainer = Color(0xFF3B1A00),
    tertiary = OrangeColors.LeafGreenDark,
    onTertiary = Color.White,
    tertiaryContainer = Color(0xFFD0F5DD),
    onTertiaryContainer = Color(0xFF062914),
    background = OrangeColors.LightBg,
    onBackground = OrangeColors.LightText,
    surface = OrangeColors.LightSurface,
    onSurface = OrangeColors.LightText,
    surfaceVariant = OrangeColors.LightCard,
    onSurfaceVariant = OrangeColors.LightTextSecondary,
    outline = OrangeColors.LightOutline,
    error = OrangeColors.DangerRed,
    onError = Color.White,
)

@Composable
fun CemuTheme(
    darkTheme: Boolean = isSystemInDarkTheme(),
    @Suppress("UNUSED_PARAMETER") dynamicColor: Boolean = false,
    content: @Composable () -> Unit,
) {
    // Always use Orange Native's citrus palette so the app keeps its distinctive orange identity
    val colorScheme = if (darkTheme) OrangeDarkColorScheme else OrangeLightColorScheme

    MaterialTheme(
        colorScheme = colorScheme,
        content = content,
    )
}

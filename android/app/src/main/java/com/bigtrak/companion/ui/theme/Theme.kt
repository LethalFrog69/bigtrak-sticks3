package com.bigtrak.companion.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val BigTrakBg = Color(0xFF121519)
val BigTrakPanel = Color(0xFF1C2026)
val BigTrakKey = Color(0xFF2E343E)
val BigTrakLedBg = Color(0xFF0C1610)
val BigTrakLedFg = Color(0xFF4AF626)
val BigTrakGreen = Color(0xFF27AE60)
val BigTrakRed = Color(0xFFC0392B)
val BigTrakBlue = Color(0xFF2E86DE)
val BigTrakAmber = Color(0xFFD97706)
val KidContainer = Color(0xFF262D38)

private val DarkScheme = darkColorScheme(
    primary = BigTrakBlue,
    onPrimary = Color.White,
    secondary = BigTrakGreen,
    onSecondary = Color.White,
    tertiary = BigTrakAmber,
    onTertiary = Color.White,
    error = BigTrakRed,
    onError = Color.White,
    background = BigTrakBg,
    onBackground = Color(0xFFE8ECF1),
    surface = BigTrakPanel,
    onSurface = Color(0xFFE8ECF1),
    surfaceVariant = BigTrakKey,
    onSurfaceVariant = Color(0xFFE8ECF1)
)

@Composable
fun BigTrakTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = DarkScheme,
        content = content
    )
}

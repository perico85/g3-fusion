package com.g3fusion.pedritapps.ui.theme

import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.graphics.Color

val G3Obsidian = Color(0xFF070B12)
val G3Surface = Color(0xFF0F172A)
val G3SurfaceHigh = Color(0xFF172236)
val G3Outline = Color(0xFF24344D)
val G3Cyan = Color(0xFF38BDF8)
val G3Emerald = Color(0xFF10B981)
val G3Amber = Color(0xFFF59E0B)
val G3Danger = Color(0xFFEF4444)
val G3Ink = Color(0xFFF1F5F9)
val G3Muted = Color(0xFF94A3B8)

private val G3ColorScheme = darkColorScheme(
    primary = G3Cyan,
    onPrimary = Color(0xFF04131E),
    primaryContainer = Color(0xFF0C2A40),
    onPrimaryContainer = Color(0xFFE0F2FE),
    secondary = G3Emerald,
    onSecondary = Color(0xFF031B12),
    secondaryContainer = Color(0xFF082E22),
    onSecondaryContainer = Color(0xFFD1FAE5),
    tertiary = G3Amber,
    background = G3Obsidian,
    onBackground = G3Ink,
    surface = G3Surface,
    onSurface = G3Ink,
    surfaceVariant = G3SurfaceHigh,
    onSurfaceVariant = G3Muted,
    outline = G3Outline,
    error = G3Danger,
)

@Composable
fun G3FusionTheme(content: @Composable () -> Unit) {
    MaterialTheme(
        colorScheme = G3ColorScheme,
        content = content,
    )
}

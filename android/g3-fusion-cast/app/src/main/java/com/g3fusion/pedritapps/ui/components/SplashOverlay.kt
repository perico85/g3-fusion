package com.g3fusion.pedritapps.ui.components

import androidx.compose.animation.core.Animatable
import androidx.compose.animation.core.FastOutSlowInEasing
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.scale
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.g3fusion.pedritapps.ui.theme.G3Cyan
import com.g3fusion.pedritapps.ui.theme.G3Emerald
import com.g3fusion.pedritapps.ui.theme.G3Ink
import com.g3fusion.pedritapps.ui.theme.G3Muted
import com.g3fusion.pedritapps.ui.theme.G3Obsidian
import kotlinx.coroutines.delay

/**
 * Ultra-snappy 0.7 s (700 ms) animated OLED splash screen introducing G3 Fusion Cast
 * before seamlessly revealing the main dashboard.
 */
@Composable
fun SplashOverlay(onFinished: () -> Unit) {
    val scale = remember { Animatable(0.86f) }
    val alpha = remember { Animatable(1f) }
    val barProgress = remember { Animatable(0f) }

    LaunchedEffect(Unit) {
        scale.animateTo(1f, animationSpec = tween(260, easing = FastOutSlowInEasing))
        barProgress.animateTo(1f, animationSpec = tween(300, easing = FastOutSlowInEasing))
        delay(60L)
        alpha.animateTo(0f, animationSpec = tween(80))
        onFinished()
    }

    Box(
        modifier = Modifier
            .fillMaxSize()
            .alpha(alpha.value)
            .background(
                Brush.radialGradient(
                    colors = listOf(Color(0xFF0E223B), G3Obsidian),
                )
            ),
        contentAlignment = Alignment.Center,
    ) {
        Column(
            horizontalAlignment = Alignment.CenterHorizontally,
            verticalArrangement = Arrangement.Center,
            modifier = Modifier.scale(scale.value),
        ) {
            Canvas(modifier = Modifier.size(104.dp)) {
                val w = size.width
                val h = size.height
                drawRoundRect(
                    brush = Brush.linearGradient(listOf(G3Cyan, G3Emerald)),
                    topLeft = Offset(w * 0.10f, h * 0.25f),
                    size = Size(w * 0.80f, h * 0.50f),
                    cornerRadius = CornerRadius(w * 0.18f, w * 0.18f),
                    style = Stroke(width = w * 0.055f),
                )
                drawCircle(
                    color = G3Cyan,
                    radius = w * 0.135f,
                    center = Offset(w * 0.34f, h * 0.50f),
                    style = Stroke(width = w * 0.045f),
                )
                drawCircle(
                    color = Color(0xFFE0F2FE),
                    radius = w * 0.045f,
                    center = Offset(w * 0.34f, h * 0.50f),
                )
                drawCircle(
                    color = G3Emerald,
                    radius = w * 0.135f,
                    center = Offset(w * 0.66f, h * 0.50f),
                    style = Stroke(width = w * 0.045f),
                )
                drawCircle(
                    color = Color(0xFFD1FAE5),
                    radius = w * 0.045f,
                    center = Offset(w * 0.66f, h * 0.50f),
                )
            }
            Spacer(Modifier.height(16.dp))
            Text(
                text = "G3 FUSION CAST",
                color = G3Ink,
                fontSize = 22.sp,
                fontWeight = FontWeight.ExtraBold,
                letterSpacing = 2.sp,
            )
            Spacer(Modifier.height(4.dp))
            Text(
                text = "DJI Goggles 3 · Wireless OLED Cinema",
                color = G3Muted,
                fontSize = 13.sp,
            )
            Spacer(Modifier.height(20.dp))
            Box(
                modifier = Modifier
                    .width(140.dp)
                    .height(4.dp)
                    .clip(RoundedCornerShape(2.dp))
                    .background(Color(0xFF1E293B))
            ) {
                Box(
                    modifier = Modifier
                        .width((140f * barProgress.value).dp)
                        .height(4.dp)
                        .clip(RoundedCornerShape(2.dp))
                        .background(Brush.horizontalGradient(listOf(G3Cyan, G3Emerald)))
                )
            }
        }
    }
}

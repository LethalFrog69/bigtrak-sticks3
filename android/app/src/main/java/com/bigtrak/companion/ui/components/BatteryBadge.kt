package com.bigtrak.companion.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

@Composable
fun BatteryBadge(
    pct: Int,
    mv: Int,
    charging: Boolean,
    kidMode: Boolean,
    modifier: Modifier = Modifier
) {
    val clamped = if (pct >= 0) pct.coerceIn(0, 100) else -1
    val fillColor = when {
        clamped < 0 -> Color(0xFF64748B)
        clamped < 20 -> Color(0xFFEF4444)
        clamped < 50 -> Color(0xFFF59E0B)
        else -> Color(0xFF27AE60)
    }

    val label = when {
        clamped < 0 -> "--%"
        !kidMode && mv > 0 -> "$clamped% · ${"%.2f".format(mv / 1000f)}V"
        else -> "$clamped%"
    }

    Row(
        modifier = modifier
            .background(Color(0xFF171B21), RoundedCornerShape(8.dp))
            .border(1.dp, Color(0xFF353C48), RoundedCornerShape(8.dp))
            .padding(horizontal = 8.dp, vertical = 5.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(5.dp)
    ) {
        Canvas(modifier = Modifier.size(width = 24.dp, height = 12.dp)) {
            val bodyW = size.width - 3.dp.toPx()
            val bodyH = size.height
            drawRoundRect(
                color = Color(0xFFCBD5E1),
                topLeft = Offset.Zero,
                size = Size(bodyW, bodyH),
                cornerRadius = CornerRadius(2.dp.toPx(), 2.dp.toPx()),
                style = Stroke(width = 1.4.dp.toPx())
            )
            // Terminal nub
            drawRoundRect(
                color = Color(0xFFCBD5E1),
                topLeft = Offset(bodyW + 0.8.dp.toPx(), bodyH * 0.28f),
                size = Size(2.2.dp.toPx(), bodyH * 0.44f),
                cornerRadius = CornerRadius(1.dp.toPx(), 1.dp.toPx())
            )
            if (clamped >= 0) {
                val pad = 2.dp.toPx()
                val maxFillW = (bodyW - pad * 2f).coerceAtLeast(1f)
                val w = (maxFillW * clamped / 100f).coerceAtLeast(2f)
                drawRoundRect(
                    color = fillColor,
                    topLeft = Offset(pad, pad),
                    size = Size(w, bodyH - pad * 2f),
                    cornerRadius = CornerRadius(1.dp.toPx(), 1.dp.toPx())
                )
            }
            if (charging) {
                val cx = bodyW * 0.5f
                val cy = bodyH * 0.5f
                val bolt = Path().apply {
                    moveTo(cx + 1f, 1.5f)
                    lineTo(cx - 4f, cy + 1f)
                    lineTo(cx + 0.5f, cy + 1f)
                    lineTo(cx - 1.5f, bodyH - 1.5f)
                    lineTo(cx + 4.5f, cy - 1f)
                    lineTo(cx, cy - 1f)
                    close()
                }
                drawPath(bolt, color = Color(0xFFFACC15))
            }
        }

        Text(
            text = label,
            color = Color(0xFFE8ECF1),
            fontSize = 11.sp,
            fontWeight = FontWeight.Bold,
            fontFamily = FontFamily.Monospace
        )
    }
}

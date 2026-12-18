package com.bigtrak.companion.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.size
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import kotlin.math.cos
import kotlin.math.sin

@Composable
fun CompassDial(
    headingDeg: Float,
    modifier: Modifier = Modifier
) {
    Column(
        modifier = modifier,
        horizontalAlignment = Alignment.CenterHorizontally
    ) {
        Box(contentAlignment = Alignment.Center) {
            Canvas(modifier = Modifier.size(110.dp)) {
                val r = size.minDimension / 2f - 4.dp.toPx()
                val cx = size.width / 2f
                val cy = size.height / 2f

                drawCircle(
                    color = Color(0xFF101A22),
                    radius = r,
                    center = Offset(cx, cy)
                )
                drawCircle(
                    color = Color(0xFF334155),
                    radius = r,
                    center = Offset(cx, cy),
                    style = Stroke(width = 2.dp.toPx())
                )

                // Cardinal ticks
                for (deg in listOf(0f, 90f, 180f, 270f)) {
                    val rad = Math.toRadians(deg.toDouble())
                    val x1 = cx + sin(rad).toFloat() * (r - 8.dp.toPx())
                    val y1 = cy - cos(rad).toFloat() * (r - 8.dp.toPx())
                    val x2 = cx + sin(rad).toFloat() * r
                    val y2 = cy - cos(rad).toFloat() * r
                    drawLine(
                        color = if (deg == 0f) Color(0xFF4AF626) else Color(0xFF64748B),
                        start = Offset(x1, y1),
                        end = Offset(x2, y2),
                        strokeWidth = 2.dp.toPx(),
                        cap = StrokeCap.Round
                    )
                }

                // +headingDeg = CCW (left), so screen angle = -headingDeg from 12 o'clock
                val rad = Math.toRadians(-headingDeg.toDouble())
                val nx = cx + sin(rad).toFloat() * (r - 12.dp.toPx())
                val ny = cy - cos(rad).toFloat() * (r - 12.dp.toPx())
                val tx = cx - sin(rad).toFloat() * 14.dp.toPx()
                val ty = cy + cos(rad).toFloat() * 14.dp.toPx()

                drawLine(
                    color = Color(0xFF4AF626),
                    start = Offset(tx, ty),
                    end = Offset(nx, ny),
                    strokeWidth = 3.dp.toPx(),
                    cap = StrokeCap.Round
                )
                drawCircle(
                    color = Color(0xFFFACC15),
                    radius = 4.dp.toPx(),
                    center = Offset(nx, ny)
                )
                drawCircle(
                    color = Color.White,
                    radius = 4.dp.toPx(),
                    center = Offset(cx, cy)
                )
            }
        }
        Text(
            text = "HDG ${"%+.1f".format(headingDeg)}°",
            color = Color(0xFF4AF626),
            fontSize = 12.sp,
            fontWeight = FontWeight.Bold,
            fontFamily = FontFamily.Monospace
        )
    }
}

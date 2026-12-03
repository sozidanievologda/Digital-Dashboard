import QtQuick

Item {
    id: root

    property var points: []
    property string valueSuffix: ""
    property int hoverIndex: -1
    property real mouseX: 0
    property real mouseY: 0

    readonly property int plotLeft: 48
    readonly property int plotRight: 18
    readonly property int plotTop: 16
    readonly property int plotBottom: 28
    readonly property var monthNames: ["янв", "фев", "мар", "апр", "май", "июн",
                                       "июл", "авг", "сен", "окт", "ноя", "дек"]

    readonly property string hoverText: {
        if (root.hoverIndex < 0 || !root.points || root.hoverIndex >= root.points.length)
            return "";
        const point = root.points[root.hoverIndex];
        if (!point)
            return "";
        const value = point.count;
        if (value === undefined || value === null || isNaN(value))
            return "";
        return root.formatMonthLong(point.date) + " · " + root.formatNumber(value)
            + (root.valueSuffix ? " " + root.valueSuffix : "");
    }

    function formatNumber(value) {
        const number = Math.round(Number(value));
        return number.toString().replace(/\B(?=(\d{3})+(?!\d))/g, " ");
    }

    function formatMonth(iso) {
        if (!iso)
            return "";
        const parts = String(iso).split("-");
        if (parts.length < 2)
            return String(iso);
        const month = root.monthNames[Number(parts[1]) - 1] || parts[1];
        return month + " " + parts[0].slice(2);
    }

    function formatMonthLong(iso) {
        if (!iso)
            return "";
        const parts = String(iso).split("-");
        if (parts.length < 2)
            return String(iso);
        const month = root.monthNames[Number(parts[1]) - 1] || parts[1];
        return month + " " + parts[0];
    }

    function valueAt(index) {
        if (!root.points || index < 0 || index >= root.points.length)
            return null;
        const value = root.points[index].count;
        if (value === undefined || value === null || isNaN(value))
            return null;
        return Number(value);
    }

    function minCount() {
        let minimum = 0;
        if (!root.points)
            return 0;
        for (let i = 0; i < root.points.length; ++i) {
            const value = root.valueAt(i);
            if (value !== null)
                minimum = Math.min(minimum, value);
        }
        return minimum;
    }

    function maxCount() {
        let maximum = 0;
        if (!root.points)
            return 0;
        for (let i = 0; i < root.points.length; ++i) {
            const value = root.valueAt(i);
            if (value !== null)
                maximum = Math.max(maximum, value);
        }
        return maximum;
    }

    function niceStep(value) {
        if (value <= 1)
            return 1;
        const exponent = Math.floor(Math.log(value) / Math.LN10);
        const fraction = value / Math.pow(10, exponent);
        let niceFraction = 10;
        if (fraction < 1.5)
            niceFraction = 1;
        else if (fraction < 2.25)
            niceFraction = 2;
        else if (fraction < 3.75)
            niceFraction = 2.5;
        else if (fraction < 7.5)
            niceFraction = 5;
        return niceFraction * Math.pow(10, exponent);
    }

    function axisMax(rawMaximum) {
        if (rawMaximum <= 4)
            return { max: 4, ticks: 4 };
        const step = niceStep(rawMaximum / 4);
        const ticks = Math.max(1, Math.ceil(rawMaximum / step));
        return { max: ticks * step, ticks: ticks };
    }

    function indexAtX(x) {
        const count = root.points ? root.points.length : 0;
        if (count === 0)
            return -1;
        const left = root.plotLeft;
        const plotWidth = root.width - root.plotLeft - root.plotRight;
        if (x < left || x > left + plotWidth)
            return -1;
        const slot = plotWidth / count;
        return Math.max(0, Math.min(count - 1, Math.floor((x - left) / slot)));
    }

    onPointsChanged: {
        hoverIndex = -1;
        canvas.requestPaint();
    }
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true
        onPaint: {
            const ctx = getContext("2d");
            ctx.clearRect(0, 0, canvas.width, canvas.height);

            const w = canvas.width;
            const h = canvas.height;
            if (w < 40 || h < 40)
                return;

            const left = root.plotLeft;
            const right = root.plotRight;
            const top = root.plotTop;
            const bottom = root.plotBottom;
            const plotWidth = w - left - right;
            const plotHeight = h - top - bottom;
            if (plotWidth <= 0 || plotHeight <= 0)
                return;

            const count = root.points ? root.points.length : 0;
            const positiveAxis = root.axisMax(root.maxCount());
            const negativeAxis = root.minCount() < 0
                ? root.axisMax(-root.minCount()) : { max: 0, ticks: 0 };
            const minimum = -negativeAxis.max;
            const maximum = positiveAxis.max;
            const tickCount = Math.max(4, positiveAxis.ticks, negativeAxis.ticks);
            const span = Math.max(1, maximum - minimum);
            const yFor = function(value) {
                return top + plotHeight - ((value - minimum) / span) * plotHeight;
            };

            ctx.font = "11px sans-serif";

            for (let i = 0; i <= tickCount; ++i) {
                const y = top + plotHeight * i / tickCount;
                const value = maximum - span * i / tickCount;

                ctx.strokeStyle = Math.abs(value) < 0.0001 ? Theme.border : Theme.grid;
                ctx.lineWidth = 1;
                ctx.beginPath();
                ctx.moveTo(left, y);
                ctx.lineTo(left + plotWidth, y);
                ctx.stroke();

                ctx.fillStyle = Theme.muted;
                ctx.textAlign = "right";
                ctx.textBaseline = "middle";
                ctx.fillText(root.formatNumber(value), left - 8, y);
            }

            const slot = count > 0 ? plotWidth / count : plotWidth;
            const barWidth = Math.max(2, Math.min(42, slot * 0.62));
            const labelStep = count <= 12 ? 1 : Math.ceil(count / 8);

            for (let i = 0; i < count; ++i) {
                const value = root.valueAt(i);
                if (value !== null) {
                    const zeroY = yFor(Math.max(minimum, Math.min(maximum, 0)));
                    const valueY = yFor(Math.max(minimum, Math.min(maximum, value)));
                    const x = left + slot * i + (slot - barWidth) / 2;
                    const barTop = Math.min(zeroY, valueY);
                    const barHeight = Math.max(1, Math.abs(valueY - zeroY));

                    ctx.fillStyle = (i === root.hoverIndex) ? Theme.accent : Theme.accentStrong;
                    ctx.fillRect(x, barTop, barWidth, barHeight);

                    if (count <= 12 && slot > 34 && value > 0) {
                        ctx.fillStyle = Theme.muted;
                        ctx.textAlign = "center";
                        ctx.textBaseline = "bottom";
                        ctx.fillText(root.formatNumber(value), x + barWidth / 2, barTop - 3);
                    }
                }

                if (i % labelStep === 0 || i === count - 1) {
                    const x = left + slot * i + slot / 2;
                    ctx.fillStyle = Theme.muted;
                    ctx.textAlign = "center";
                    ctx.textBaseline = "top";
                    ctx.fillText(root.formatMonth(root.points[i].date), x, top + plotHeight + 8);
                }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        onPositionChanged: function(mouse) {
            root.mouseX = mouse.x;
            root.mouseY = mouse.y;
            root.hoverIndex = root.indexAtX(mouse.x);
        }
        onExited: root.hoverIndex = -1
    }

    Rectangle {
        id: tooltip
        visible: root.hoverText.length > 0
        width: tooltipText.implicitWidth + 18
        height: tooltipText.implicitHeight + 12
        radius: 7
        color: Theme.card
        border.width: 1
        border.color: Theme.border
        x: Math.max(8, Math.min(root.width - width - 8, root.mouseX - width / 2))
        y: Math.max(8, root.mouseY - height - 14)

        Text {
            id: tooltipText
            anchors.centerIn: parent
            text: root.hoverText
            color: Theme.text
            font.pixelSize: 11
        }
    }

    Connections {
        target: Theme
        function onDarkChanged() {
            canvas.requestPaint();
        }
    }
}

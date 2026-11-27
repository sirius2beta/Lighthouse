import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.15
import QtQuick.Effects

import DeNovoViewer 1.0
import DeNovoViewer.Boat 1.0


import QtQml.Models
import org.freedesktop.gstreamer.Qt6GLVideoItem

Item {
    id: _root
    property Item pipView
    property Item pipState: videoPipState
    property bool isFull: videoPipState.state === videoPipState.fullState
    property string videoObjectName //required, bind to C++ gstreamer g_object_set
    property int display_no: 0
    property int h_resolution: 1080
    property int w_resolution: 1920
    property real ratio: w_resolution/h_resolution

    PipState {
        id:         videoPipState
        pipView:    _root.pipView
        isDark:     true
    }

    Material.theme: Material.Dark
    Material.accent: Material.Purple
    property bool controlHide: true
    property int _index: 0
    property VideoItem videoItem

    property var labelMap : [
        "person",         "bicycle",    "car",           "motorbike",     "aeroplane",   "bus",           "train",
        "truck",          "boat",       "traffic light", "fire hydrant",  "stop sign",   "parking meter", "bench",
        "bird",           "cat",        "dog",           "horse",         "sheep",       "cow",           "elephant",
        "bear",           "zebra",      "giraffe",       "backpack",      "umbrella",    "handbag",       "tie",
        "suitcase",       "frisbee",    "skis",          "snowboard",     "sports ball", "kite",          "baseball bat",
        "baseball glove", "skateboard", "surfboard",     "tennis racket", "bottle",      "wine glass",    "cup",
        "fork",           "knife",      "spoon",         "bowl",          "banana",      "apple",         "sandwich",
        "orange",         "broccoli",   "carrot",        "hot dog",       "pizza",       "donut",         "cake",
        "chair",          "sofa",       "pottedplant",   "bed",           "diningtable", "toilet",        "tvmonitor",
        "laptop",         "mouse",      "remote",        "keyboard",      "cell phone",  "microwave",     "oven",
        "toaster",        "sink",       "refrigerator",  "book",          "clock",       "vase",          "scissors",
        "teddy bear",     "hair drier", "toothbrush"
    ]


    Rectangle{
        id: background
        anchors.fill: parent
        color: isFull?"#000000":"#222222"
        radius: isFull?0:10
        clip: true
        border.width: isFull?0:1

        GstGLQt6VideoItem {
            id: video
            objectName: videoObjectName
            anchors.fill: parent
            anchors.margins: 1
        }
        Item{
            id: _flightIndicator
            anchors.fill: parent
            visible: isFull
            Image {
                anchors.verticalCenter: parent.verticalCenter
                anchors.horizontalCenter: parent.horizontalCenter
                height: 80
                fillMode: Image.PreserveAspectFit
                id: _thumbnail2
                source: "qrc:/res/videoMiddleIndicater.png"
            }
        }
    }

    VideoView{
        id: flight_indicator
        visible: isFull
        anchors.fill: parent
        rollAngle:-parseFloat(DeNovoViewer.sensorManager.mav1Model.get(6).displayValue)*57.29
        pitch:parseFloat(DeNovoViewer.sensorManager.mav1Model.get(5).displayValue)*57.29
    }


    ListModel {
        id: detect_model
    }

    // AI偵測框
    // ==========
    Repeater {
        id: detection_box
        model: detect_model
        delegate: Rectangle {
            visible: isFull && (videoItem.AIType == 1)
            x: model.x
            y: model.y
            width: model.width
            height: model.height
            color: "transparent"
            property int lw: 2
            property string box_color: "#55ff88"
            Rectangle{
                x: 0
                y:-35
                width:30
                height:30
                color: box_color
                radius: 4
                border.width: 2
                border.color: "#ffffff"
                Image {
                    anchors.margins: 2
                    anchors.fill: parent
                    source: "qrc:/res/warning.png"
                }
            }

            Text{
                x: 40
                y: -30
                text: String(model.cy/100)+" m"
                color: box_color
            }


            Rectangle{
                color: box_color
                width: parent.width/3
                height:lw
            }
            Rectangle{
                color: box_color
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                width: parent.width/3
                height: lw
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                y:parent.height-height
                width: parent.width/3
                height: lw
            }
            Rectangle{
                color: box_color
                y:parent.height-height
                width: lw
                height:parent.height/3
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                y:parent.height-height
                width: parent.width/3
                height:lw
            }
            Rectangle{
                color: box_color
                x:parent.width-width
                y:parent.height-height
                width: lw
                height: parent.height/3
            }
        }
    }
    // 測距雷達
    // ==========
    Rectangle{
        id: radar
        visible: isFull
        width:parent.height/5
        height: parent.height/5
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.margins: 10
        color: "#333333"
        border.color: "#555555"
        radius:width/2
        opacity: 0.5
        clip: true
        Image {
            anchors.fill: parent
            source: "qrc:/res/radar.png"
        }



        Repeater {
            model: detect_model
            delegate: Rectangle {
                width:4
                height:4
                x: -model.cx*5/parent.radius-width/2+parent.radius
                y: (model.cy>0 ||model.cy<5)? -model.cy*5/parent.radius+parent.radius: 0
                color:"#ff5555"
            }
        }
    }

    // 海草偵測視窗
    // 新的海草偵測回傳使用API取得海草照片與遮罩
    Rectangle{
        visible: videoItem.AIType === 2
        anchors.fill: parent
        color: "transparent"
        Image {
            id: seagrassPhotoBase
            anchors.fill: parent
            anchors.margins: 1 // 避開邊框
            fillMode: Image.PreserveAspectFit
            source: ""
        }
        Item {
            width: seagrassPhotoBase.paintedWidth
            height: seagrassPhotoBase.paintedHeight
            anchors.centerIn: seagrassPhotoBase // 對齊底圖中心
            //visible: maskSwitch.checked
            visible: true
            Image {
                id: seagrassPhotoMask
                source: ""
                anchors.fill: parent
                fillMode: Image.Stretch
                visible: false // 依然作為來源，不直接顯示
            }

            // 💡 Qt 6 使用 MultiEffect 實現染色
            MultiEffect {
                anchors.fill: parent
                source: seagrassPhotoMask

                // 將圖片「著色」為紅色
                colorization: 1.0       // 啟用著色
                colorizationColor: "#FF0000" // 設定為紅色

                // 調整透明度
                opacity: 0.5
                maskEnabled: true
                maskSource: seagrassPhotoMask

            }
            Text {
                anchors.centerIn: parent
                text: {
                    if (seagrassPhotoBase.status === Image.Loading) return "圖片載入中..."
                    if (seagrassPhotoBase.status === Image.Error) return "圖片載入失敗"
                    return ""
                }
                color: "#888888"
                font.pointSize: 9
            }
        }

    }

    Timer {
            id: seagrassUpdateTimer
            interval: 5000 // 1000毫秒 = 1秒
            repeat: true
            running: videoItem && videoItem.AIType === 2 // 只有在 AIType 為 2 時才啟動計時器

            onTriggered: {
                // --- 1. 設定原圖 URL ---
                var boatIP = "100.127.136.93"
                if (DeNovoViewer.boatManager && DeNovoViewer.boatManager.activeBoat) {
                    if (DeNovoViewer.boatManager.activeBoat.primaryConnected) {
                        boatIP = DeNovoViewer.boatManager.activeBoat.PIP
                    } else {
                        boatIP = DeNovoViewer.boatManager.activeBoat.SIP
                    }
                }

                var apiBaseUrl = "http://" + boatIP + ":5000/api/image/";

                // 加入時間戳記避免 QML Image Cache 導致圖片無法更新
                var timestamp = new Date().getTime();

                seagrassPhotoBase.source = apiBaseUrl + "latest?t=" + timestamp;
                seagrassPhotoMask.source = apiBaseUrl + "latestmask?t=" + timestamp;

                console.log("Updated Seagrass: " + seagrassPhotoBase.source)
            }
        }

    // 目前視窗編號
    // ==========
    Rectangle{
        id: video_display_no
        width: 200
        height: 200
        color: "#55555555"
        radius: 10
        anchors.centerIn: parent
        visible: isFull
        Text{
            anchors.centerIn: parent
            text: display_no
            color: "#bbbbbb"
            font.pixelSize: 80
        }
    }
    // 自適應影片長寬
    Connections {
        target: videoItem
        function onVideoPlayed(){
            console.log("play")
            if(videoItem.qualityIndex === 0){
                _root.w_resolution = 1920
                _root.h_resolution = 1080
            }else if(videoItem.qualityIndex === 1){
                _root.w_resolution = 1280
                _root.h_resolution = 720
            }else if(videoItem.qualityIndex === 2){
                _root.w_resolution = 640
                _root.h_resolution = 480
            }else if(videoItem.qualityIndex === 2){
                _root.w_resolution = 320
                _root.h_resolution = 240
            }



        }
    }
    // 偵測框顯示邏輯
    Connections {
        target: videoItem
        function onDetectionMatrixModelChanged(model){
            // 安全檢查：確保解析度大於 0
            if (_root.h_resolution <= 0 || _root.w_resolution <= 0) return;

            var count = model.length / 7
            var videoRatio = 1
            var dx = 0
            var dy = 0

            // 使用明確的 _root.ratio 以避免變數找不到的問題
            if (background.width / background.height > _root.ratio) {
                // 寬度有餘，影像高度填滿，左右留黑邊
                videoRatio = background.height / _root.h_resolution
                dx = (background.width - (background.height * _root.ratio)) / 2
                dy = 0
            } else {
                // 高度有餘，影像寬度填滿，上下留黑邊
                videoRatio = background.width / _root.w_resolution
                dy = (background.height - (background.width / _root.ratio)) / 2
                dx = 0
            }
            detect_model.clear()
            for(var i = 0; i < count; i++){
                // 計算縮放後的座標
                var box_x = model[i*7 + 1] * videoRatio + dx
                var box_y = model[i*7 + 2] * videoRatio + dy
                var box_w = model[i*7 + 3] * videoRatio
                var box_h = model[i*7 + 4] * videoRatio

                // 確保數值不是 NaN
                if (!isNaN(box_x)) {
                    detect_model.append({
                        "x": box_x,
                        "y": box_y,
                        "width": box_w,
                        "height": box_h,
                        "cx": model[i*7 + 5],
                        "cy": model[i*7 + 6]
                    })
                }
            }
        }
    }
    Rectangle{
        id: border
        anchors.fill: parent
        color: "#00000000"
        //radius: isFull?0:10
        border.width: isFull?0:1
        border.color: "#555555"
    }

    onIsFullChanged: fade_in_out_animation.start()
    SequentialAnimation{
        id: fade_in_out_animation
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 1 ; duration:100}
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 1 ; duration:500}
        PropertyAnimation{ target: video_display_no; property: "opacity"; to: 0 ; duration:500}

    }

    function setIndex(index){
        _index = index
        videoItem = DeNovoViewer.videoManager.getVideoItem(index)
        videoItem.setBlockID(_index)
    }

    Component.onCompleted: {
        setIndex(_index)
    }

}

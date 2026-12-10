package com.inkbrain.companion.sync

import android.service.quicksettings.Tile
import android.service.quicksettings.TileService

class SyncTileService : TileService() {
    override fun onStartListening() {
        super.onStartListening()
        qsTile?.apply {
            state = if (SyncStateHolder.state.value.isRunning) Tile.STATE_ACTIVE else Tile.STATE_INACTIVE
            label = "InkBrain Sync"
            updateTile()
        }
    }

    override fun onClick() {
        super.onClick()
        SyncForegroundService.startSync(applicationContext)
        qsTile?.apply {
            state = Tile.STATE_ACTIVE
            updateTile()
        }
    }
}

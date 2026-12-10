package com.inkbrain.companion.sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test

class SyncStateTest {
    @Before
    fun setUp() {
        SyncStateHolder.reset()
    }

    @Test
    fun tryStartRejectsConcurrentRun() {
        assertTrue(SyncStateHolder.tryStart("Connecting..."))
        assertTrue(SyncStateHolder.state.value.isRunning)
        assertFalse(SyncStateHolder.tryStart("Duplicate"))
    }

    @Test
    fun updateProgressIgnoredWhenNotRunning() {
        SyncStateHolder.updateProgress("Should be ignored", 0.5f)
        assertEquals(SyncState.Idle, SyncStateHolder.state.value)
    }

    @Test
    fun transitionsCompleteAndAllowRestart() {
        assertTrue(SyncStateHolder.tryStart("Syncing..."))
        SyncStateHolder.updateProgress("Uploading", 0.4f)
        assertEquals(SyncState.Running("Uploading", 0.4f), SyncStateHolder.state.value)

        SyncStateHolder.completeSuccess("Done")
        assertEquals(SyncState.Success("Done"), SyncStateHolder.state.value)
        assertFalse(SyncStateHolder.state.value.isRunning)

        assertTrue(SyncStateHolder.tryStart("Again"))
        SyncStateHolder.cancel()
        assertEquals(SyncState.Cancelled, SyncStateHolder.state.value)
    }
}

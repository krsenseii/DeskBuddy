package com.deskbuddy.app

import android.app.Application

class DeskBuddyApp : Application() {
    override fun onCreate() {
        super.onCreate()
        Reminders.createChannel(this)
    }
}

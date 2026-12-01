package dev.aos.controlcenter.aosd

import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.ServiceConnection
import android.os.IBinder
import dev.aos.controlcenter.IAosService

/**
 * Opportunistic binder client for the future aosd daemon.
 *
 * aosd is not part of the base image yet, so every failure mode (package not
 * installed, package-visibility block, dead binder, RemoteException) degrades to
 * [State.ABSENT]/[State.ERROR] and the UI keeps working on /proc//sys data.
 */
class AosServiceClient(context: Context) {

    enum class State(val label: String) {
        IDLE("denenmedi"),
        CONNECTING("bağlanıyor…"),
        CONNECTED("bağlı"),
        ABSENT("servis yok"),
        ERROR("hata")
    }

    private val appContext: Context = context.applicationContext

    var state: State = State.IDLE
        private set

    var detail: String? = null
        private set

    private var service: IAosService? = null
    private var listener: ((State) -> Unit)? = null
    private var bound = false

    private val connection = object : ServiceConnection {
        override fun onServiceConnected(name: ComponentName?, binder: IBinder?) {
            service = try {
                IAosService.Stub.asInterface(binder)
            } catch (t: Throwable) {
                null
            }
            if (service == null) {
                state = State.ERROR
                detail = "binder null"
            } else {
                state = State.CONNECTED
                detail = null
            }
            listener?.invoke(state)
        }

        override fun onServiceDisconnected(name: ComponentName?) {
            service = null
            state = State.ABSENT
            detail = "bağlantı koptu"
            listener?.invoke(state)
        }

        override fun onBindingDied(name: ComponentName?) {
            service = null
            state = State.ABSENT
            detail = "binding öldü"
            listener?.invoke(state)
        }

        override fun onNullBinding(name: ComponentName?) {
            service = null
            state = State.ABSENT
            detail = "null binding"
            listener?.invoke(state)
        }
    }

    fun bind(onChange: (State) -> Unit) {
        listener = onChange
        if (state == State.CONNECTED && service != null) {
            onChange(state)
            return
        }
        state = State.CONNECTING
        val intent = Intent(ACTION).setComponent(ComponentName(PACKAGE, SERVICE))
        try {
            bound = appContext.bindService(intent, connection, Context.BIND_AUTO_CREATE)
            if (!bound) {
                state = State.ABSENT
                detail = "bindService false (aosd kurulu değil)"
            }
        } catch (t: Throwable) {
            bound = false
            state = State.ABSENT
            detail = t.javaClass.simpleName + ": " + (t.message ?: "")
        }
        onChange(state)
    }

    fun unbind() {
        if (bound) {
            try {
                appContext.unbindService(connection)
            } catch (t: Throwable) {
                // already unbound / never bound — ignore
            }
            bound = false
        }
        service = null
        if (state == State.CONNECTED) {
            state = State.IDLE
        }
    }

    /** Calls IAosService.getMetrics(); null when not connected or the call fails. */
    fun metrics(): String? {
        val binderService = service ?: return null
        return try {
            binderService.metrics
        } catch (t: Throwable) {
            detail = t.javaClass.simpleName + ": " + (t.message ?: "")
            null
        }
    }

    companion object {
        const val PACKAGE = "dev.aos.aosd"
        const val SERVICE = "dev.aos.aosd.AosService"
        const val ACTION = "dev.aos.aosd.AOS_SERVICE"
    }
}

# Event Loop:
Each loop iteration waits for any readiness events, then reacts to events without blocking, so that all sockets are processed without delay.

---

## Process:
- Application Checks if any of the connections want to read or write or close
- If Not, it just checks them again, until one of them wants to
- If Yes, then it polls the os using the poll syscall, to check if the port is ready for reading or writing
    - Even the acception of new connections by the listener has to be polled to be read ready.
- The os is polled to until atleast one of the file descriptor is ready to be read or written to
- When one is, a non blocking read or write is done, using the buffer in the application for the connection
- This loop repeats for the next cycle

> [!NOTE]
> Everything in this loop is done in non blocking mode, except the polling
> Polling is done in blocking mode which can be interuptted by the OS
> Polling only unblocks when atleast one of the event is ready to be done

# A signal that arrives while a thread performs an S2C call doesn't block it

`tests/signal-during-s2c.c`, run inside Darling:

```sh
cc signal-during-s2c.c -o signal-during-s2c && ./signal-during-s2c 20   # seconds
```

A child waits on a semaphore again and again while its parent allocates and frees memory in its task (which the
server asks the waiting thread to do) and sends it signals. Every wait must end, with its own result.

Replies to a thread used to be held back until it had answered an S2C call. A signal that arrived between the call and
the answer sent `interrupt_enter`, whose reply was held back too: the thread waited for that reply, and the server for
the answer. Now they are held back only until the call has been sent, which is all that is needed for the thread to
get the call first.

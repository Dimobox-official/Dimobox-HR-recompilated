"""Adjust the verified single-machine host in the generated tree only."""
def adjust_scheduler(source):
    def edit(old,new):
        nonlocal source
        if source.count(old)!=1:
            raise ValueError("unexpected scheduler source: "+old[:54])
        source=source.replace(old,new)
    # This host multiplexes all guest workers on the same register file.
    # Expose the same topology to the PEB, scheduler, and Win32 queries.
    edit("    if (count > 32) count = 32;", """#ifdef RECOMP_THREADED
    if (count > 32) count = 32;
#else
    if (count > 3) count = 3;
#endif""")
    # One prime CPU leaves no other big core for a waking guest thread.
    # Preserve the old policy when the highest tier already has peers.
    edit("    for (int i = 0; i < cpus; ++i) if (value[i] == best) { CPU_SET(i, &big_cores); ++big_cores_count; }",
         """    if (!native_worker_original_valid) return;
    /* A gap in sysfs must not hide an allowed CPU from the ranking. */
    for (int i = cpus; i < CPU_SETSIZE; ++i)
        if (CPU_ISSET(i, &native_worker_original_mask)) return;
    int fastest = 0;
    long second = worst;
    for (int i = 0; i < cpus; ++i) {
        if (value[i] == best) ++fastest;
        else if (value[i] > second) second = value[i];
    }
    const long floor_value = fastest == 1 && second > worst ? second : best;
    for (int i = 0; i < cpus; ++i) {
        if (value[i] < floor_value || !CPU_ISSET(i, &native_worker_original_mask)) continue;
        CPU_SET(i, &big_cores);
        ++big_cores_count;
    }
    if (!big_cores_count) return;""")
    edit("    ++ticket_serving;\n    pthread_cond_broadcast(MCOND(ticket_serving));\n    pthread_mutex_unlock",
         "    ++ticket_serving;\n    if (ticket_next != ticket_serving) pthread_cond_broadcast(MCOND(ticket_serving));\n    pthread_mutex_unlock")
    # Consume already-ready single objects under the same mutex as the slow
    # path. If not ready, the original loop rechecks after the handoff.
    edit("    int blocking = timeout != 0 && void_host_gate_owned();","""    if (count == 1 && !extra && timeout && void_host_gate_owned()) {
        pthread_mutex_lock(&wait_lock);
        int ready = object_ready(objects[0], tid);
        if (ready) object_consume(objects[0], tid);
        pthread_mutex_unlock(&wait_lock);
        if (ready) return WAIT_OBJECT_0_;
    }
    int blocking = timeout != 0 && void_host_gate_owned();""")
    return source

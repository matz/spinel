# spinel: not-cruby -- uses Spinel-only ffi_source and ffi_func
# A host that runs Spinel code on stacks of its own (a coroutine scheduler's
# 48 KB stacks, say) sets sp_thread_stack_lo/hi to the stack it switched to.
# The allocator's slow paths keep SP_STACK_MARGIN (64 KB) above lo and raise
# SystemStackError inside it (sp_stack_headroom_low), so on such a stack every
# allocation raised, the raise's own included, and the process died with
# "stack level too deep". sp_thread_stack_margin sets the margin for the
# thread's bounds; 0 keeps SP_STACK_MARGIN.
#
# The C below narrows the bounds to 48 KB below the current frame, as a host
# switching to a 48 KB stack would, and sets a 16 KB margin. Recursion that
# allocates past the slab (a malloc'd string on every level) runs some levels
# down until the headroom check raises; the error is rescued, the bounds are
# put back, and the program goes on.
module Bounds
  ffi_source <<~'C'
    static char *sp_tm_lo, *sp_tm_hi;
    static size_t sp_tm_margin;
    long sp_tm_narrow(long room, long margin) {
      char here;
      sp_tm_lo = sp_thread_stack_lo; sp_tm_hi = sp_thread_stack_hi; sp_tm_margin = sp_thread_stack_margin;
      if (!sp_thread_stack_hi) return 0;
      sp_thread_stack_lo = &here - room;
      sp_thread_stack_margin = (size_t)margin;
      return 1;
    }
    long sp_tm_restore(void) {
      sp_thread_stack_lo = sp_tm_lo; sp_thread_stack_hi = sp_tm_hi; sp_thread_stack_margin = sp_tm_margin;
      return 1;
    }
  C
  ffi_func :sp_tm_narrow, [:long, :long], :long
  ffi_func :sp_tm_restore, [], :long
end

def dig(acc)
  s = "x" * 5000
  acc << s.size
  dig(acc)
end

def depth_with(margin)
  acc = []
  armed = Bounds.sp_tm_narrow(48 * 1024, margin)
  begin
    dig(acc)
  rescue SystemStackError
  end
  Bounds.sp_tm_restore
  [armed, acc.size]
end

armed, depth = depth_with(16 * 1024)
puts armed
puts depth > 0
puts "survived"

# ObjectSpace.define_finalizer / undefine_finalizer, spliced by the parser
# when a program (or a library it requires) names them. The rest of
# ObjectSpace (each_object, count_objects) needs a live-object
# index or weak references the collector does not keep, and stays
# unsupported; ObjectSpace::WeakMap is builtins/weak_map.rb, keyed by identity.
#
# The callables live here, in FINALIZERS (with the object's id, the argument
# they are called with), which keeps them alive; the runtime (lib/sp_gc.c)
# watches the objects without keeping them alive and, once one has been
# collected, calls back `run` with the callable's index -- after the
# collection, never inside it. Registrations still standing at exit run then.
# The three tables are every thread's: each use of them stands between `lock`
# and `unlock` (sp_sched_table_lock), with no call of a method in it.
module ObjectSpace
  module Finalizers__
    ffi_source <<~C
      #include <stdint.h>
      void sp_fin_set_runner(void (*)(int64_t));
    C
    ffi_callback :runner_fn, [:long], :void
    ffi_func :sp_fin_set_runner, [:runner_fn], :void
    native_func :register,     [:any, :int], :void, "sp_fin_register"
    native_func :unregister_one, [:any], :int,    "sp_fin_unregister_one"
    native_func :lock,         [], :void, "sp_sched_table_lock"
    native_func :unlock,       [], :void, "sp_sched_table_unlock"

    FINALIZERS = []
    IDS = []
    FREE = []

    def self.hold(pr, id)
      lock
      idx = FREE.pop || FINALIZERS.size
      FINALIZERS[idx] = pr
      IDS[idx] = id
      unlock
      idx
    end

    def self.release(idx)
      lock
      FINALIZERS[idx] = nil
      IDS[idx] = nil
      FREE << idx
      unlock
    end

    def self.run(idx)
      lock
      pr = FINALIZERS[idx]
      id = IDS[idx]
      unlock
      release(idx)
      begin
        pr.call(id) if pr
      rescue Exception
        # a finalizer's exception is dropped, as CRuby does, and the others
        # still run
      end
      nil
    end
  end

  Finalizers__.sp_fin_set_runner(Finalizers__.method(:run))

  def self.define_finalizer(obj, pr = nil, &blk)
    pr ||= blk
    raise ArgumentError, "wrong type argument #{pr.class} (should be callable)" unless pr.respond_to?(:call)
    if obj.nil? || obj == true || obj == false || obj.is_a?(Integer) || obj.is_a?(Float) || obj.is_a?(Symbol)
      raise ArgumentError, "cannot define finalizer for #{obj.class}"
    end
    Finalizers__.register(obj, Finalizers__.hold(pr, obj.object_id))
    [0, pr]
  end

  def self.undefine_finalizer(obj)
    while (idx = Finalizers__.unregister_one(obj)) >= 0
      Finalizers__.release(idx)
    end
    obj
  end
end

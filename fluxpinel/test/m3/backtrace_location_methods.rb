# Reflection on native builtin classes with responds.inc rows:
# Thread::Backtrace::Location and Binding.
require "delegate"

p [:loc_own, Thread::Backtrace::Location.instance_methods(false).sort]
p [:loc_pub_own, Thread::Backtrace::Location.public_instance_methods(false).sort]
p [:loc_priv_own, Thread::Backtrace::Location.private_instance_methods(false).sort]
p [:loc_prot_own, Thread::Backtrace::Location.protected_instance_methods(false).sort]
p [:loc_has_path, Thread::Backtrace::Location.instance_methods.include?(:path)]
p [:loc_has_to_s, Thread::Backtrace::Location.instance_methods.include?(:to_s)]

p [:loc_mdef,
   Thread::Backtrace::Location.method_defined?(:path),
   Thread::Backtrace::Location.method_defined?(:path, false),
   Thread::Backtrace::Location.method_defined?(:to_s, false),
   Thread::Backtrace::Location.method_defined?(:class),
   Thread::Backtrace::Location.method_defined?(:class, false),
   Thread::Backtrace::Location.method_defined?(:no_such),
   Thread::Backtrace::Location.private_method_defined?(:puts),
   Thread::Backtrace::Location.private_method_defined?(:puts, false)]

# DelegateClass(Thread::Backtrace::Location), used by ActiveSupport and ActionDispatch.
class LocProxy < DelegateClass(Thread::Backtrace::Location)
  def tag
    "#{base_label}:#{lineno}"
  end
end

def sample_frame
  caller_locations(1, 1).first
end

loc = sample_frame
proxy = LocProxy.new(loc)
p [:proxy_eq, proxy.path == loc.path, proxy.lineno == loc.lineno, proxy.base_label == loc.base_label]
p [:proxy_tag, proxy.tag == "#{loc.base_label}:#{loc.lineno}"]
p [:loc_methods_own, loc.methods(false)]
p [:loc_has_lineno, loc.methods.include?(:lineno)]

# Binding reflection uses the same table path.
p [:bind_mdef,
   Binding.method_defined?(:eval),
   Binding.method_defined?(:eval, false),
   Binding.method_defined?(:no_such),
   Binding.instance_methods(false).include?(:local_variables),
   Binding.private_instance_methods(false)]

# A subclass of a native class with a table row sees the methods of its base.
class SubLoc < Thread::Backtrace::Location; end
p [:sub_loc,
   SubLoc.instance_methods.include?(:path),
   SubLoc.method_defined?(:path),
   SubLoc.method_defined?(:path, false),
   SubLoc.instance_methods(false).include?(:path),
   SubLoc.method_defined?(:no_such)]
um = SubLoc.instance_method(:path)
p [:sub_loc_owner, um.owner, um.name]
p [:sub_loc_bind, um.bind(loc).call == loc.path]
class SubBinding < Binding; end
p [:sub_binding,
   SubBinding.method_defined?(:receiver),
   SubBinding.method_defined?(:receiver, false),
   SubBinding.instance_method(:receiver).owner]
p [:sub_binding_bind, SubBinding.instance_method(:receiver).bind(binding).call == self]

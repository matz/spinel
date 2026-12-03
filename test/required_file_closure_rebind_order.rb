# Top-level local in a required file mutated by a closure: evaluating the
# receiver ahead of an argument that invokes the closure must see the pre-mutation
# value (fwd_local_closure_written must scan the required file's scope body,
# not only the entry file's root).
require_relative "required_file_closure_rebind_order/lib"

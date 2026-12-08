# A file required under a condition may return from its top level: the
# statements after a return that may run are not sure to have run when the
# require has, so the constant is the one written before the return.
if [1].size > 0
  require_relative "load_required_lib_returns_early_lib/pick"
  p Pick.new.tag
  p Pick.name
end

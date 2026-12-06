# A file required under a condition runs its own top level whenever the
# require does, but a statement in a branch of that file only when its
# branch is taken: the constant the taken branch assigns is the one read.
if [1].size > 0
  require_relative "load_required_conditional_constant_in_lib_lib/pick"
  p Pick.new.tag
  p Pick.name
end

# An `inherited` hook that calls, by a name made at run time, a method requiring a computed path loads the file there,
# ahead of the program's own require of it.
require_relative "computed_require_run_by_inherited/base"
require_relative "computed_require_run_by_inherited/hooked"
class Pl < Base
end
puts "between"
require_relative "computed_require_run_by_inherited/plug"
p Plug.api, Plug.new.x

# An open require in a method alongside a dynamic send leaves later required
# files in separate regions, yet an unconditional acyclic top-level require
# chain (ext -> wrap -> core) still orders core before ext's alias_method,
# and a subclass's own singleton def + alias (DateTime.rfc822 -> rfc2822)
# does not misread the superclass's method as an inherited alias target.
def req_dep(p)
  require p
end

def dyn_call(obj, name)
  obj.public_send(name)
end

dyn_call(1, ARGV.empty? ? :to_s : :inspect)

require_relative "alias_unplaced_req_ext"

d = MyDate.new(5)
p(d + 3)
p(d + [2])
p MyDate.rfc2822("x")
p MyDateTime.rfc822("x")

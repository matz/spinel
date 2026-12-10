require "json"

# Unincluded module and uninstantiated class defining a String builtin name
# with a non-String return must not widen boxed calls to poly while codegen
# takes the builtin fast path (as happened compiling tools/cext-record.rb with
# JSON#dump gated and JSON::Coder uninstantiated).
module UnincludedDump
  def self.dump(o, io = nil)
    return o if io.nil?
    io
  end

  def dump(o, io = nil)
    UnincludedDump.dump(o, io)
  end
end

module DeadOnlyDump
  def dump(o)
    o == 1 ? 1 : "a"
  end
end

class NeverBuilt
  include DeadOnlyDump
end

# Modules that ARE mixed into live classes (directly, transitively, or via
# prepend) must stay live in poly inference so their differing return types
# still widen the call and dispatch properly.
module LiveBase
  def chomp
    42
  end
end

module LiveMid
  include LiveBase
end

class LiveIncluded
  include LiveMid
end

module LivePrepended
  def chop
    99
  end
end

class LivePrep
  prepend LivePrepended
end

# Modules included at the top level (toplevel_includes) must also stay live in
# poly inference and codegen.
module TopIncluded
  def squeeze
    77
  end
end

include TopIncluded

def render_dumps(list)
  out = []
  list.each do |id|
    out << "id=#{id.dump}" if id != 1
  end
  out
end

def call_chomp(x)
  x.chomp
end

def call_chop(x)
  x.chop
end

def call_squeeze(x)
  x.squeeze
end

parsed = JSON.parse(JSON.pretty_generate({ "ids" => ["foo", "bar\n"] }))
puts render_dumps(parsed["ids"]).join(",")
puts render_dumps(["hi", 1]).join(",")
puts call_chomp("abc\n").inspect
puts call_chomp(LiveIncluded.new).inspect
puts call_chop("abc!").inspect
puts call_chop(LivePrep.new).inspect
puts call_squeeze("aabb").inspect
puts call_squeeze(self).inspect

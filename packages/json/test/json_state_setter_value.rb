# JSON::State writers give nil, as CRuby's C State does, when called with send
# or through a Method, while storing the coerced setting.
# spinel: share
require "json"

# Has the same writers, so a call on either class finds its method at run time.
class Settings
  def allow_nan=(v); @allow_nan = v; end
  def ascii_only=(v); @ascii_only = v; end
  def script_safe=(v); @script_safe = v; end
  def strict=(v); @strict = v; end
  def max_nesting=(v); @max_nesting = v; end
  def depth=(v); @depth = v; end
  def indent=(v); @indent = v; end
  def space=(v); @space = v; end
  def space_before=(v); @space_before = v; end
  def object_nl=(v); @object_nl = v; end
  def array_nl=(v); @array_nl = v; end
  def buffer_initial_length=(v); @buffer_initial_length = v; end
  def as_json=(v); @as_json = v; end
end

class AsJsonHook
  def to_proc = proc { |x| x }
end

def w_allow_nan(x, v) = [x.send(:allow_nan=, v), x.method(:allow_nan=).call(v)]
def w_ascii_only(x, v) = [x.send(:ascii_only=, v), x.method(:ascii_only=).call(v)]
def w_script_safe(x, v) = [x.send(:script_safe=, v), x.method(:script_safe=).call(v)]
def w_strict(x, v) = [x.send(:strict=, v), x.method(:strict=).call(v)]
def w_max_nesting(x, v) = [x.send(:max_nesting=, v), x.method(:max_nesting=).call(v)]
def w_depth(x, v) = [x.send(:depth=, v), x.method(:depth=).call(v)]
def w_indent(x, v) = [x.send(:indent=, v), x.method(:indent=).call(v)]
def w_space(x, v) = [x.send(:space=, v), x.method(:space=).call(v)]
def w_space_before(x, v) = [x.send(:space_before=, v), x.method(:space_before=).call(v)]
def w_object_nl(x, v) = [x.send(:object_nl=, v), x.method(:object_nl=).call(v)]
def w_array_nl(x, v) = [x.send(:array_nl=, v), x.method(:array_nl=).call(v)]
def w_buf_len(x, v) = [x.send(:buffer_initial_length=, v), x.method(:buffer_initial_length=).call(v)]
def w_as_json(x, v) = [x.send(:as_json=, v), x.method(:as_json=).call(v)]

s = JSON::State.new
p s.send(:allow_nan=, 1), s.method(:allow_nan=).call(nil), s.allow_nan?
p s.send(:ascii_only=, 1), s.method(:ascii_only=).call(nil), s.ascii_only?
p s.send(:script_safe=, 1), s.method(:script_safe=).call(nil), s.script_safe?
p s.send(:strict=, 1), s.method(:strict=).call(nil), s.strict?
p s.send(:max_nesting=, false), s.max_nesting
p s.method(:max_nesting=).call(5), s.max_nesting
p s.send(:depth=, 3), s.depth
p s.method(:depth=).call(nil), s.depth
p s.send(:indent=, "  "), s.indent, s.method(:indent=).call(nil), s.indent
p s.send(:space=, " "), s.space, s.method(:space=).call(false), s.space
p s.send(:space_before=, " "), s.space_before, s.method(:space_before=).call(nil), s.space_before
p s.send(:object_nl=, "\n"), s.object_nl, s.method(:object_nl=).call(nil), s.object_nl
p s.send(:array_nl=, "\n"), s.array_nl, s.method(:array_nl=).call(nil), s.array_nl
p s.send(:buffer_initial_length=, 0), s.buffer_initial_length
p s.method(:buffer_initial_length=).call(2048), s.buffer_initial_length
pr = proc { |x| x }
p s.send(:as_json=, pr), s.as_json.equal?(pr)
p s.method(:as_json=).call(AsJsonHook.new), s.as_json.class

st = Settings.new
p w_allow_nan(st, 1), w_allow_nan(s, 1), s.allow_nan?
p w_ascii_only(st, 1), w_ascii_only(s, 1), s.ascii_only?
p w_script_safe(st, 1), w_script_safe(s, 1), s.script_safe?
p w_strict(st, 1), w_strict(s, 1), s.strict?
p w_max_nesting(st, 7), w_max_nesting(s, 7), s.max_nesting
p w_depth(st, 2), w_depth(s, 2), s.depth
p w_indent(st, "\t"), w_indent(s, "\t"), s.indent
p w_space(st, " "), w_space(s, " "), s.space
p w_space_before(st, " "), w_space_before(s, " "), s.space_before
p w_object_nl(st, "\n"), w_object_nl(s, "\n"), s.object_nl
p w_array_nl(st, "\n"), w_array_nl(s, "\n"), s.array_nl
p w_buf_len(st, 512), w_buf_len(s, 512), s.buffer_initial_length
p w_as_json(st, pr)[0].equal?(pr), w_as_json(s, pr), s.as_json.equal?(pr)

begin
  s.send(:buffer_initial_length=, 1.5)
rescue TypeError => e
  p [e.class, e.message]
end
begin
  s.send(:as_json=, nil)
rescue TypeError => e
  p [e.class, e.message]
end

# Direct assignment still gives the right-hand side.
p (s.allow_nan = 1), (s.indent = "  "), (s.depth = 4), (s.max_nesting = false)
p (s.buffer_initial_length = 2048), (s.as_json = pr).equal?(pr)

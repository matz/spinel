# Edge cases for class-body macros: frame-state arguments evaluated before a
# macro frame opens, class_variable_set values/conditions depending on exposed
# Strings, nested macro calls with side effects returning unknown arguments,
# and hidden-local names avoiding collisions with class-body and macro locals.
class Module
  def remember(value) = class_variable_set(:@@saved, value)
  def ignore_place(_loc) = class_variable_set(:@@ok, 1)

  def capture_val
    s = @s
    ignored = yield
    class_variable_set(:@@len, s.length)
  end

  def capture_unless
    s = @s
    ignored = yield
    class_variable_set(:@@cond, 1) unless s.empty? && class_variable_defined?(:@@cond)
  end

  def capture_or_write
    s = @s
    ignored = yield
    len = nil
    len ||= s.length
    class_variable_set(:@@len, len)
  end

  def set_len(n) = class_variable_set(:@@len, n)
  def capture_splat_val
    s = @s
    ignored = yield
    set_len(*[s.length])
  end

  def helper_default(s, len = s.length) = class_variable_set(:@@len, len)
  def capture_splat_default
    s = @s
    ignored = yield
    helper_default(*[s])
  end

  def marker(v)
    class_variable_set(:@@seen, 1)
    v
  end
  def sink(v) = class_variable_set(:@@value, v)
  def build(v) = sink(marker(v))

  def shared_reader_simple(*syms, default: nil)
    syms.each do |sym|
      class_eval("def self.#{sym}; @@#{sym}; end")
      sym_default_value = (block_given? && default.nil?) ? yield : default
      class_variable_set("@@#{sym}", sym_default_value) unless sym_default_value.nil? && class_variable_defined?("@@#{sym}")
    end
  end

  def local_ctv1_macro(name, v)
    __ctv1 = +"hello"
    define_method(name) { __ctv1 }
    class_variable_set(:@@v, v)
  end

  def save_uplus(text)
    class_variable_set(:@@text, text)
    text = +text
    text << "ok"
  end

  def save_tos(text)
    class_variable_set(:@@text, text)
    text = text.to_s
    text << "ok"
  end

  def save_or(text)
    class_variable_set(:@@text, text)
    text = text || "fallback"
    text << "ok"
  end

  def save_arr(arr)
    class_variable_set(:@@arr, arr)
    a = Array(arr)
    a << :x
  end

  def save_box_first(text)
    class_variable_set(:@@text, text)
    box = [text]
    text = nil
    s = box.first
    s << "ok"
  end

  def save_frozen_uplus(text)
    class_variable_set(:@@text, text)
    text = +text
    text << "def self.answer = 42"
    class_eval(text)
  end

  def save_box_freeze(arr)
    class_variable_set(:@@arr, arr)
    box = [arr]
    f = box.first.freeze
    f.size
  end

  def save_each_freeze(arr)
    class_variable_set(:@@arr, arr)
    [arr].each do |x|
      f = x.freeze
      f.size
    end
  end
end

class C1
  remember(block_given?)
  ignore_place(caller_locations(1, 1).first)
end
p [C1.class_variable_get(:@@saved), C1.class_variable_get(:@@ok)]

class C2
  @s = "#{:a}"
  def self.mutate_s = @s << "bc"
  capture_val { mutate_s; nil }
end
p C2.class_variable_get(:@@len)

class C2b
  @@cond = 9
  @s = +""
  def self.mutate_s = @s << "x"
  capture_unless { mutate_s; nil }
end
p C2b.class_variable_get(:@@cond)

class C2c
  @s = "#{:a}"
  def self.mutate_s = @s << "bc"
  capture_or_write { mutate_s; nil }
end
p C2c.class_variable_get(:@@len)

class C2d
  @s = "#{:a}"
  def self.mutate_s = @s << "bc"
  capture_splat_val { mutate_s; nil }
end
p C2d.class_variable_get(:@@len)

class C2e
  @s = "#{:a}"
  def self.mutate_s = @s << "bc"
  capture_splat_default { mutate_s; nil }
end
p C2e.class_variable_get(:@@len)

class C3
  build(Array.new(0))
end
p [C3.class_variable_defined?(:@@seen), C3.class_variable_get(:@@value)]

class C5a
  __ctv1 = 5
  shared_reader_simple :x, default: Array.new(1) { 9 }
  p [__ctv1, C5a.x]
end

class C5b
  local_ctv1_macro(:greet, Array.new(1) { 9 })
end
p [C5b.new.greet, C5b.class_variable_get(:@@v)]

class C6a; save_uplus(+""); end
class C6b; save_tos(+""); end
class C6c; save_or(+""); end
class C6d; save_arr([]); end
class C6e; save_box_first(+""); end
class C6f; save_frozen_uplus(""); end
class C6g; save_box_freeze([]); end
class C6h; save_each_freeze([]); end
p [C6a.class_variable_get(:@@text),
   C6b.class_variable_get(:@@text),
   C6c.class_variable_get(:@@text),
   C6d.class_variable_get(:@@arr),
   C6e.class_variable_get(:@@text),
   C6f.class_variable_get(:@@text),
   C6f.answer,
   C6g.class_variable_get(:@@arr).frozen?,
   C6h.class_variable_get(:@@arr).frozen?]

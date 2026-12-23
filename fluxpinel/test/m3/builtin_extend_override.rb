# Extending a builtin instance (Proc, String, Array, Hash) with a module that
# overrides a builtin method (such as ActiveSupport::TaggedLogging::Formatter
# overriding Proc#call) must dispatch to the extended module ahead of the
# builtin method, while a module included in the builtin class itself remains
# shadowed by the builtin method even when the instance has a singleton class.
module TagCall
  def call(msg)
    super("[TAG] #{msg}")
  end
end

fn = proc { |x| "out:#{x}" }
fn.extend(TagCall)
p [:proc_extend, fn.call("hi")]

module FancyStr
  def upcase
    "<#{super}>"
  end
end

s = +"abc"
s.extend(FancyStr)
p [:str_extend, s.upcase]

module FancyAry
  def size
    super + 100
  end
end

a = [1, 2, 3]
a.extend(FancyAry)
p [:ary_extend, a.size]

module FancyHash
  def [](k)
    "v=#{super}"
  end
end

h = { a: 1 }
h.extend(FancyHash)
p [:hash_extend, h[:a]]

# Prepend on singleton class of a builtin also takes precedence
p2 = proc { |x| x * 2 }
p2.singleton_class.prepend(Module.new { def call(x); super(x + 1); end })
p [:proc_singleton_prepend, p2.call(5)]

# Module included in a builtin class is still shadowed even with an unrelated singleton method
module ShadowedSize
  def size
    -1
  end
end
Array.include(ShadowedSize)
a2 = [1, 2]
def a2.unrelated = :ok
p [:still_shadowed, a2.size, a2.unrelated, a2.method(:size).call]

# Combined: class-included ShadowedSize must not intercept super from
# singleton-extended or singleton-prepended overrides (direct or via Method)
module FancyAry2
  def size
    super + 1000
  end
end

module PrepSing
  def size
    super + 10_000
  end
end

a3 = [1, 2]
a3.extend(FancyAry)
p [:ext_with_included, a3.size, a3.method(:size).call]

a4 = [1, 2, 3]
a4.extend(FancyAry)
a4.extend(FancyAry2)
p [:ext2_with_included, a4.size, a4.method(:size).call]

a5 = [1, 2]
a5.extend(FancyAry)
a5.singleton_class.prepend(PrepSing)
p [:prep_ext_with_included, a5.size, a5.method(:size).call]

a6 = [1, 2]
a6.singleton_class.prepend(PrepSing)
p [:prep_only_with_included, a6.size, a6.method(:size).call]

a7 = [1, 2]
a7.extend(FancyAry)
def a7.size
  super + 1
end
p [:def_ext_with_included, a7.size, a7.method(:size).call]

p [:unbound_array, Array.instance_method(:size).bind(a3).call]

class SubAry < Array
  def size
    super + 50
  end
end
p [:sub_ary_with_included, SubAry.new([1, 2]).size]

# Feature-gated builtin methods (e.g. IO#raw from io/console) do not shadow
# included modules after an unrelated require, and requiring the feature
# invalidates cached lookups.
require "thread"
module CustomRaw
  def raw
    :custom_raw
  end
end
IO.include(CustomRaw)
p [:io_raw_before_console, IO.instance_method(:raw).owner]
require "io/console"
p [:io_raw_after_console, IO.instance_method(:raw).owner]

module PrepAry
  def size
    super + 200
  end
end
a8 = [1, 2]
a8.extend(FancyAry)
Array.prepend(PrepAry)
p [:prep_ary_and_ext, a8.size, [1, 2].size]

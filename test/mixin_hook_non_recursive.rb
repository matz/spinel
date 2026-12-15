# Non-recursive included, prepended and extended hooks: mixing in a helper
# module directly or through a class_eval string, calling base.extend M from
# M.included when M.extended does not recurse back, repeating include M on the
# same class or another class, defining a hook inside class_eval text, and a
# method_defined? guard folded by the compiler.

module Helper
  def self.included(base)
    puts "helper included #{base}"
  end
  def helper_val = :helper
end

module PrepHelper
  def self.prepended(base)
    puts "prephelper prepended #{base}"
  end
  def prep_val = :prep
end

module ExtHelper
  def self.extended(base)
    puts "exthelper extended #{base}"
  end
  def ext_val = :ext
end

module Main
  def self.included(base)
    puts "main included #{base}"
    base.include Helper
    base.class_eval("include Helper")
    base.extend Main
    base.class_eval { define_method(:main_tag) { :main } }
  end
  def self.extended(base)
    puts "main extended #{base}"
    base.extend ExtHelper
  end
  def self.prepended(base)
    puts "main prepended #{base}"
    base.prepend PrepHelper
  end
end

class First
  include Main
  include Main
end

class Second
  include Main
  prepend Main
end

module Maker
  def self.included(base)
    base.class_eval("module Inner; def self.included(b); b.include Maker; end; end")
  end
  def maker_val = :maker
end

class Third
  include Maker
end

class Third
  include Third::Inner
end

module Guarded
  def self.included(base)
    unless base.method_defined?(:once)
      base.class_eval { def once = :once }
      base.include Guarded
    end
  end
end

class Fourth
  include Guarded
end

p [First.new.helper_val, First.new.main_tag, First.ext_val]
p [Second.new.helper_val, Second.new.prep_val, Second.ext_val]
p Third.new.maker_val
p Fourth.new.once

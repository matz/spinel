# A define_method or define_singleton_method block in a method body can write
# captured outer locals and parameters through a regex's named capture.
class K
  def self.mk(n)
    w = "init"
    define_method(:set_str) do |s|
      /(?<w>\d+)/ =~ s
      w
    end
    define_method(:get_str) { w }
    :ok
  end

  def self.mk_poly(v)
    x = 10
    define_method(:set_poly) do |s|
      /(?<x>\d+)/ =~ s
      x
    end
    define_method(:get_poly) { x }
    define_method(:set_param) do |s|
      /(?<v>\d+)/ =~ s
      v
    end
    define_method(:get_param) { v }
    :ok
  end

  def self.mk_buf
    b = +"start"
    b << "!"
    define_method(:set_buf) do |s|
      /(?<b>[a-z]+)/ =~ s
      b
    end
    define_method(:get_buf) { b }
    :ok
  end

  def self.mk_nested
    cur = "zero"
    define_method(:via_iter) do |items|
      items.each { |s| /(?<cur>\d+)/ =~ s }
      cur
    end
    define_method(:via_lambda) do |s|
      fn = ->(x) { /(?<cur>[a-z]+)/ =~ x; cur }
      fn.call(s)
    end
    define_method(:shadow_param) do |cur|
      /(?<cur>\d+)/ =~ "n99"
      cur
    end
    define_method(:via_default) do |a = ((/(?<cur>\d+)/ =~ "d7"); cur)|
      [a, cur]
    end
    define_method(:get_nested) { cur }
    :ok
  end

  def self.mk_arr_elem
    arr = [10, 20]
    x = arr[0]
    define_method(:set_arr) do |s|
      /(?<x>\d+)/ =~ s
      x
    end
    define_method(:get_arr) { x }
    :ok
  end

  def self.mk_write_only
    z = "initial"
    define_method(:set_z) { |s| /(?<z>\d+)/ =~ s; :done }
    define_method(:get_z) { z }
    :ok
  end

  def self.mk_singleton
    tag = "none"
    define_singleton_method(:set_tag) do |s|
      /(?<tag>\w+)/ =~ s
      tag
    end
    define_singleton_method(:get_tag) { tag }
    :ok
  end
end

K.mk(3)
o = K.new
p [:str_init, o.get_str]
p [:str_match, o.set_str("ab42"), o.get_str]
p [:str_nomatch, o.set_str("zzz"), o.get_str]

K.mk_poly(5)
p [:poly_init, o.get_poly, o.get_param]
p [:poly_match, o.set_poly("k88"), o.get_poly]
p [:param_match, o.set_param("p77"), o.get_param]
p [:param_nomatch, o.set_param("nope"), o.get_param]

K.mk_buf
p [:buf_init, o.get_buf]
p [:buf_match, o.set_buf("123abc456"), o.get_buf]
p [:buf_nomatch, o.set_buf("12345"), o.get_buf]

K.mk_arr_elem
p [:arr_init, o.get_arr]
p [:arr_match, o.set_arr("n42"), o.get_arr]

K.mk_write_only
p [:wo_init, o.get_z]
p [:wo_set, o.set_z("v99"), o.get_z]

K.mk_nested
p [:nest_iter, o.via_iter(["x1", "y23"]), o.get_nested]
p [:nest_lambda, o.via_lambda("99hi88"), o.get_nested]
p [:nest_shadow, o.shadow_param(123), o.get_nested]
p [:nest_default, o.via_default, o.get_nested]

K.mk_singleton
p [:sg_init, K.get_tag]
p [:sg_match, K.set_tag("hello!"), K.get_tag]

# The definitions of a class body in a value (--dump-load-record, record_unplaced_defs_main.rb.load-record): an
# include, an attr, a def, a visibility change, an alias and an undef in a class body written as an argument run
# where its statement does, so they are placed at it (end=yes for the reader, the alias and the def). A class body
# behind `&&` is placed conditionally (`may`, end=unknown). A body in a value that defines `initialize` is placed,
# while one that defines `initialize_copy` (still barred by lr_kin_barred) stays held (`unplaced`, end=no).
module M; def hi = "hi"; end
p(class G
  include M
  attr_reader :z
  def y = 1
  private :y
  alias_method :w, :y
  undef_method :hi
  self
end)
p(false && (class H
  include M
  attr_reader :z
  def y = 1
  private :y
  alias_method :w, :y
  undef_method :hi
  self
end))
p(class J
  def initialize(x) = 1
  def plain = 2
  self
end)
p(class U
  def initialize_copy(o) = 1
  def plain = 2
  self
end)

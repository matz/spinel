# `alias_method m, m` with a name the run gives beside a method_added of a
# class at the end of a deep chain of Hash subclasses, each written in two
# headers: the guard reads each class once (not twice per level), and the
# hook is no module's, so the alias lowers.
class C0 < Hash; end
class C0 < Hash; end
class C1 < C0; end
class C1 < C0; end
class C2 < C1; end
class C2 < C1; end
class C3 < C2; end
class C3 < C2; end
class C4 < C3; end
class C4 < C3; end
class C5 < C4; end
class C5 < C4; end
class C6 < C5; end
class C6 < C5; end
class C7 < C6; end
class C7 < C6; end
class C8 < C7; end
class C8 < C7; end
class C9 < C8; end
class C9 < C8; end
class C10 < C9; end
class C10 < C9; end
class C11 < C10; end
class C11 < C10; end
class C12 < C11; end
class C12 < C11; end
class C13 < C12; end
class C13 < C12; end
class C14 < C13; end
class C14 < C13; end
class C15 < C14; end
class C15 < C14; end
class C16 < C15; end
class C16 < C15; end
class C17 < C16; end
class C17 < C16; end
class C18 < C17; end
class C18 < C17; end
class C19 < C18; end
class C19 < C18; end
class C20 < C19; end
class C20 < C19; end
class C21 < C20; end
class C21 < C20; end
class C22 < C21; end
class C22 < C21; end
class C23 < C22; end
class C23 < C22; end
class C24 < C23; end
class C24 < C23; end
class C25 < C24; end
class C25 < C24; end
class C26 < C25; end
class C26 < C25; end
class C27 < C26; end
class C27 < C26; end
class C28 < C27; end
class C28 < C27; end
class C29 < C28; end
class C29 < C28; end
class C30 < C29; end
class C30 < C29; end
class C30
  def method_added(m) = self[:added] = m
end
class Box
  def size = 1
  def self.keep(m) = alias_method(m, m)
end
p Box.keep([:size, :x][ARGV.size]), C30.new.respond_to?(:method_added)

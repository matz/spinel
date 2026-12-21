# The call point is known here. A later argument must not change the copy.
class C
  def original = 1
  def self.snapshot
    alias copied original
    nil
  end
end
p C.snapshot, (class C; def original = 2; end)
p C.new.copied

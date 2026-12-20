# spinel: reject-unsupported: target resolves to a single fixed method
# The instance installer can run before the second definition in the
# first statement of its call window. The final body would return 2.
class Sample
  def original = 1
  def snapshot
    alias copied original
    nil
  end
end

p Sample.new.snapshot, (class Sample; def original = 2; end)
p Sample.new.copied

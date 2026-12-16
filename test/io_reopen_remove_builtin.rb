# spinel: gc-stress
# No Ruby body replaces File#size. Lookup must still see the edit.
def check(f, name)
  p f.respond_to?(:size)
  p f.respond_to?(name)
  begin
    p [f, 1][0].size == File.size(__FILE__)
  rescue NoMethodError
    p :missing_boxed
  end
  p f.size == File.size(__FILE__)
rescue NoMethodError
  p :missing_typed
end

f = File.open(__FILE__)
check(f, :size)
begin
  class File
    remove_method 42, :size
  end
rescue TypeError => e
  p e.message
end
check(f, :size)
class File
  remove_method :size
end
check(f, :size)
p File.stat(__FILE__).size == File.size(__FILE__)
f.close

class IO
  remove_method :initialize_copy
  def self.remove_method(name)
    p name
  end
  remove_method :custom
end

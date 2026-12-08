# A reopened Hash#dup that stores a Symbol key answers a Hash with that key
# kept: the empty literal that receives it is typed as the general Hash, so
# the key is neither turned into its to_s nor refused.
class Hash
  def dup
    r = super
    r[:dup] = true
    r
  end
end
begin
  p({}.dup)
rescue TypeError => e
  puts "TypeError: #{e.message}"
end

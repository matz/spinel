# Rest and trailing parameters of a splatted String array refer to the
# original elements, just like the leading parameter.
def give_strings(strings)
  yield(*strings)
end

strings = [+"a", +"b", +"c", +"d"]
give_strings(strings) do |first, *middle, last|
  p [first.equal?(strings[0]), middle[0].equal?(strings[1]), last.equal?(strings[3])]
  first << "1"
  middle[0] << "2"
  GC.start
  last << "3"
  p [first, middle, last]
end
p strings

give_strings([+"only"]) do |first, *middle, last|
  p [first, middle, last]
end

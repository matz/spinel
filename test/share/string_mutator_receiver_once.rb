# Neither safe navigation nor a second mutation may replay the receiver.
def pick(values, index)
  p index
  values[index]
end

def suffix
  puts "suffix"
  "!"
end

s = +"abc"
values = [s]
p (pick(values, 0))&.concat(suffix).equal?(s)
p pick(values, 1)&.concat(suffix)
p (pick(values, 0)).force_encoding("UTF-8").equal?(s)
p s

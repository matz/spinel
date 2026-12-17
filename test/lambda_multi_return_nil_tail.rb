f = ->(take) do
  return 1, 2 if take
  nil
end
p f.call(true)
p f.call(false)

g = ->(take) do
  begin
    return 3, 4 if take
  ensure
    puts :cleanup
  end
  nil
end
p g.call(true)
p g.call(false)

i = 0
while i < 2
  begin; Wh; puts "wfound#{i}"; rescue NameError; puts "wne#{i}"; end
  class Wh; end
  i += 1
end

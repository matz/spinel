# An Array or Hash literal in `when` is never === a String, the empty ones too.
def str(f) = f ? nil : "a"
p(case str(false)
  when [] then 1
  when {} then 2
  when [str(false)] then 3
  else 4
  end)
case str(true)
when [] then p 1
when {} then p 2
when nil then p 3
end
s = "q"
p(case s when [], {}, "q" then 5 end)
case s
when [] then p :array
when {} then p :hash
else p :none
end

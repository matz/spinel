def replace_first(a)
  a[0] = "gone"
  GC.start
  "!"
end

def saved(a)
  s = a[0]
  s + (s = a[1]; replace_first(a))
end

def saved_mut(a)
  s = a[0]
  s + (s << "?"; s = a[1]; replace_first(a))
end

def saved_nil(a)
  s = a[9]
  begin
    s + (s = a[1]; "!")
  rescue NoMethodError
    [:raised, s]
  end
end

def saved_shovel(a)
  s = a[0]
  res = (s << (s = a[1]; replace_first(a)))
  [res, s]
end

def saved_closure(a)
  s = a[0]
  fn = -> { s = a[1]; replace_first(a) }
  s + fn.call
end

def saved_block(a)
  s = a[0]
  res = s.gsub(/o/) { s = a[1]; replace_first(a) }
  [res, s]
end

p [:saved, saved(["old".dup, "other".dup])]
p [:saved_mut, saved_mut(["old".dup, "other".dup])]
p [:saved_nil, saved_nil(["old".dup, "other".dup])]
p [:saved_shovel, saved_shovel(["old".dup, "other".dup])]
p [:saved_closure, saved_closure(["old".dup, "other".dup])]
p [:saved_block, saved_block(["old".dup, "other".dup])]

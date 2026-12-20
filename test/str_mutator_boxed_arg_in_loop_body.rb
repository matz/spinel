# A String mutator's boxed argument, assigned in a block body that runs
# in place under a boxed count, is converted where the body reads it.

def pair(i) = (i < 0 ? [nil, 0] : ["h", "c#{i}"])

def prepend_each(n)
  out = +''
  n.times do |i|
    _, ch = pair(i)
    out.prepend(ch)
  end
  out
end

def strip_each(n)
  out = +'c0c1x'
  n.times do |i|
    _, ch = pair(i)
    out.delete_prefix!(ch)
  end
  out
end

def with_default(key, arg: 1)
  deleted = +''
  arg.times do
    if deleted.size < 10
      _, ch = pair(deleted.size)
      deleted.prepend(ch)
    end
  end
  [key, deleted]
end

n = [2, "z"].first
p prepend_each(n)
p strip_each(n)
p with_default(:once)
p with_default(:twice, arg: n)

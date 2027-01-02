def held_by_lambda_answer(z)
  a = [3, 1, 2, 2]
  f = -> { a }
  c = f.call
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

def held_by_lambda_argument(z)
  a = [3, 1, 2, 2]
  f = ->(x) { x }
  c = f.(a)
  c[c.size + 2] = 9 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

held_by_lambda_answer(nil)
held_by_lambda_answer(1)
held_by_lambda_argument(nil)
held_by_lambda_argument(1)

def float_by_lambda_argument(z)
  a = [3.5, 1.5, 2.5, 2.5]
  f = ->(x) { x }
  c = f.(a)
  c[c.size + 2] = 9.5 if z
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

float_by_lambda_argument(nil)
float_by_lambda_argument(1)

def broken_out_of_the_lambda
  a = [3, 1]
  b = [7, 8]
  f = ->(&blk) { blk.call; a }
  c = f.call { break b }
  c[c.size + 2] = 9
  i = 0
  while i < b.size
    v = b[i]
    p v
    i += 1
  end
end

def lambda_with_a_block
  a = [3, 1]
  f = ->(&blk) { blk.call; a }
  c = f.call { 1 }
  c[c.size + 2] = 9
  i = 0
  while i < a.size
    v = a[i]
    p v
    i += 1
  end
end

broken_out_of_the_lambda
lambda_with_a_block

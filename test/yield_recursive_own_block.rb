# A recursive call with a block of its own is a site of the yield too.
def lit(n, &b)
  return lit(n - 1) { "lit" } if n > 0
  1.then { yield }
end
p lit(0) { 3 }, lit(2) { 4 }

def called(n, &b)
  return called(n - 1) { "lit" } if n > 0
  b.call
end
p called(0) { 3 }, called(2) { 4 }

def none(n)
  return none(n - 1) { yield; nil } if n > 0
  x = yield
  x
end
p none(0) { 3 }, none(2) { 4 }

# The block answers the very yield: no value of its own.
def passes(n)
  return passes(n - 1) { yield } if n > 0
  1.then { yield }
end
p passes(0) { 3 }, passes(2) { 4 }

def text(n)
  return text(n - 1) { yield.to_s } if n > 0
  1.then { yield }
end
p text(0) { 3 }, text(2) { 4 }, text(0) { text(1) { 5 } }

def div(n)
  return div(n - 1) { 12 / yield } if n > 0
  12 / yield
end
p div(0) { 3 }, div(1) { 4 }, div(1) { 2.5 }

def arr(n)
  return arr(n - 1) { yield } if n > 0
  a = yield
  a << 0
  a
end
p arr(0) { [1, 2] }, arr(2) { [1.5] }

# Several such calls, in a program that stores a nil through a boxed Array.
def many(n)
  return many(n - 1) { yield } if n > 6
  return many(n - 1) { yield } if n > 5
  return many(n - 1) { yield } if n > 4
  return many(n - 1) { yield } if n > 3
  return many(n - 1) { yield } if n > 2
  return many(n - 1) { yield } if n > 1
  @got = yield
  @got
end
p many(0) { [1] }, many(3) { "x" }
h = { 1 => 2 }
list = [1, 2, 3]
[list, "x"].each { |x| x << h[9] if x.is_a?(Array) }
p list

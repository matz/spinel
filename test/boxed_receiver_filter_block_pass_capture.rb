# A filter on a boxed Array or Hash takes `&predicate` once, before the
# walk: a predicate that assigns a new Proc to its variable
# does not change the block of later elements.

def flip
  proc { |*args| @pred = proc { |*rest| false }; true }
end

h = [{ a: 1, b: 2 }, 0][0]
a = [[1, 2, 3], 0][0]

%i[select filter reject].each do |m|
  predicate = proc { |*args| predicate = proc { |*rest| false }; true }
  p h.send(m, &predicate)
  predicate = proc { |*args| predicate = proc { |*rest| false }; true }
  p a.send(m, &predicate)
end

predicate = proc { |*args| predicate = proc { |*rest| false }; true }
p h.select(&predicate)
predicate = proc { |*args| predicate = proc { |*rest| false }; true }
p a.reject(&predicate)

@pred = flip
p h.filter(&@pred)
@pred = flip
p a.select(&@pred)

h2 = [{ a: 1, b: 2, c: 3 }, 0][0]
predicate = proc { |*args| predicate = proc { |*rest| false }; true }
p h2.select!(&predicate), h2
a2 = [[1, 2, 3], 0][0]
predicate = proc { |*args| predicate = proc { |*rest| false }; true }
p a2.keep_if(&predicate), a2
h3 = [{ a: 1, b: 2 }, 0][0]
predicate = proc { |*args| predicate = proc { |*rest| true }; false }
p h3.delete_if(&predicate), h3
a3 = [[1, 2, 3], 0][0]
predicate = proc { |*args| predicate = proc { |*rest| true }; false }
p a3.reject!(&predicate), a3

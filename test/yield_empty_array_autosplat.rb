def one_empty; yield []; end

one_empty { |a, b| p [a, b] }
one_empty { |a,| p a }
one_empty { |a, b, *c| p [a, b, c] }
one_empty { |a, *r| p [a, r] }
one_empty { |a, b = 3| p [a, b] }
one_empty { |a, (b, c)| p [a, b, c] }
one_empty { |*a| p a }
one_empty { |a| p a }
one_empty { |a, b| p a.nil? }
one_empty { |a, b| p(a || :dflt) }

def paren_empty; yield([]); end
paren_empty { |a, b| p [a, b] }

def mixed; yield [1, 2]; yield []; end
mixed { |a, b| p [a, b] }

def two_values; yield [], 1; end
two_values { |a, b| p [a, b] }

# Hash#fetch's KeyError names its key by an inspect cut to 65 characters
# (counted in characters), the last three "..."; ENV.fetch's and
# Thread#fetch's name the whole key.
k = "a" * 100
begin; {}.fetch(k); rescue KeyError => e; p e.message; end
begin; {}.fetch(:"#{"b" * 100}"); rescue KeyError => e; p e.message; end
begin; ENV.fetch("c" * 100); rescue KeyError => e; p e.message; end
begin; {}.fetch([1] * 40); rescue KeyError => e; p e.message; end
h = { 1 => 2 }
begin; h.fetch("d" * 66); rescue KeyError => e; p e.message; end
begin; h.fetch("e" * 63); rescue KeyError => e; p e.message; end
begin; h.fetch_values(1, "f" * 70); rescue KeyError => e; p e.message; end
begin; {x: 1} => {aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa: 1}; rescue NoMatchingPatternKeyError => e; p e.message; end
s = Struct.new(:a)
begin; s.new(1).deconstruct_keys(nil).fetch(:"#{"g" * 80}"); rescue KeyError => e; p e.message; end
begin; {}.fetch("é" * 80); rescue KeyError => e; p e.message; end
begin; Thread.current.fetch("t" * 100); rescue KeyError => e; p e.message.size; end
h2 = { "k" => 1 }
h2.default = nil
begin; h2.fetch("x" * 64); rescue KeyError => e; p e.message; end

# inject and reduce over the with_index of an Enumerator held in a local
# fold the [element, index] pairs.
arr = ["bb", "a"]
e = arr.each
begin; p e.with_index.map { |s, i| i }; rescue NoMethodError => x; p x.message; end
begin; p e.with_index.to_a; rescue NoMethodError => x; p x.message; end
begin; p e.with_index.inject(0) { |acc, (s, i)| acc + i }; rescue NoMethodError => x; p x.message; end
begin; p e.with_index.reduce(0) { |acc, (s, i)| acc + i }; rescue NoMethodError => x; p x.message; end
begin; p e.inject("") { |acc, s| acc + s }; rescue NoMethodError => x; p x.message; end
f = [1, 2].each
begin; p f.with_index.inject(0) { |acc, (s, i)| acc + s + i }; rescue NoMethodError => x; p x.message; end

h = {a: [[1,2],3]}
p h.transform_values! { |((a,b),c)| [a,b,c] }
g = {b: [1,2,3]}
p g.transform_values! { |(a,*b)| [a,b] }

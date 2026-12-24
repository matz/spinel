rows = [["a","c"],["b","d"],["a","a"]]
rows.each { |r| b, e = r; p (b..e).to_a }

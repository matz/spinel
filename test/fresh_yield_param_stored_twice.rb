def each_opt
  yield "a" + ""
end
store = {}
each_opt { |v| store[:a] = v; store[:b] = v }
store[:a] << "!"
p store

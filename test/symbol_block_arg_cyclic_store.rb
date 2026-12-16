# A Hash stored into itself many times before one of its values is
# passed as a block: the Symbols the value can hold are found once per
# container, so the compile stays short.
h = { x: :succ }
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
h[:cycle] = h
p [1, 2].map(&h.fetch(:x))

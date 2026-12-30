require_relative "inittables"
GC.start
p InitTables::TABLE[1]
p InitTables::TABLE.frozen?, InitTables::TABLE[1].frozen?, InitTables::TABLE[1][0].frozen?
p InitTables::LIST[0][0][0].equal?(InitTables::TABLE[1])
p InitTables::LIST[0][0][1].equal?(InitTables::TABLE[1])

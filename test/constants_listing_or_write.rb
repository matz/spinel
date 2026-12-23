class OrwTa
  LIMIT ||= 1
  p constants.sort
end
class OrwTb
  FIRST = constants
  i = 0
  until i == 2
    i += 1
    LIMIT ||= i
  end
  p FIRST, constants.sort, LIMIT
end
module OrwM
  EARLY = constants
  SIZE ||= 4
  SIZE ||= 5
  p EARLY, constants.sort, SIZE
end
p OrwM.constants.sort

def wrap(o, k)
  return [o] unless o.is_a?(Array)
  case k
  when 0 then 0
  when 1 then 1
  when 2 then 2
  when 3 then 3
  when 4 then 4
  when 5 then 5
  when 6 then 6
  when 7 then 7
  when 8 then 8
  when 9 then 9
  when 10 then 10
  when 11 then 11
  when 12 then 12
  when 13 then 13
  when 14 then 14
  when 15 then 15
  when 16 then 16
  when 17 then 17
  when 18 then 18
  when 19 then 19
  when 20 then 20
  when 21 then 21
  when 22 then 22
  when 23 then 23
  when 24 then 24
  when 25 then 25
  when 26 then 26
  when 27 then 27
  when 28 then 28
  when 29 then 29
  when 30 then 30
  when 31 then 31
  when 32 then 32
  when 33 then 33
  when 34 then 34
  when 35 then 35
  when 36 then 36
  when 37 then 37
  when 38 then 38
  when 39 then 39
  when 40 then 40
  when 41 then 41
  when 42 then 42
  when 43 then 43
  when 44 then 44
  when 45 then 45
  when 46 then 46
  when 47 then 47
  when 48 then 48
  when 49 then 49
  when 50 then 50
  when 51 then 51
  when 52 then 52
  when 53 then 53
  when 54 then 54
  when 55 then 55
  when 56 then 56
  when 57 then 57
  when 58 then 58
  when 59 then 59
  when 60 then 60
  when 61 then 61
  when 62 then o.to_a
  else o.to_ary
  end
end

a = [1, 2]
p wrap(a, 62).equal?(a), wrap(a, 63).equal?(a), wrap(3, 0)

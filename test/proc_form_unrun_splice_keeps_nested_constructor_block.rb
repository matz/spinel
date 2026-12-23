# Inside a splice past the rename budget (its method's proc form unwritten), a construction whose initialize
# yields splices with its block: the plain construction would drop it.
class Child
  attr_reader :got
  def initialize(n)
    @n = n
    @got = yield(n * 2)
  end
end
class Big
  def initialize(xs) = @xs = xs
  def each_many(k, &blk)
    v0 = k + 0
    v1 = k + 1
    v2 = k + 2
    v3 = k + 3
    v4 = k + 4
    v5 = k + 5
    v6 = k + 6
    v7 = k + 7
    v8 = k + 8
    v9 = k + 9
    v10 = k + 10
    v11 = k + 11
    v12 = k + 12
    v13 = k + 13
    v14 = k + 14
    v15 = k + 15
    v16 = k + 16
    v17 = k + 17
    v18 = k + 18
    v19 = k + 19
    v20 = k + 20
    v21 = k + 21
    v22 = k + 22
    v23 = k + 23
    v24 = k + 24
    v25 = k + 25
    v26 = k + 26
    v27 = k + 27
    v28 = k + 28
    v29 = k + 29
    v30 = k + 30
    v31 = k + 31
    v32 = k + 32
    v33 = k + 33
    v34 = k + 34
    v35 = k + 35
    v36 = k + 36
    v37 = k + 37
    v38 = k + 38
    v39 = k + 39
    v40 = k + 40
    v41 = k + 41
    v42 = k + 42
    v43 = k + 43
    v44 = k + 44
    v45 = k + 45
    v46 = k + 46
    v47 = k + 47
    v48 = k + 48
    v49 = k + 49
    v50 = k + 50
    v51 = k + 51
    v52 = k + 52
    v53 = k + 53
    v54 = k + 54
    v55 = k + 55
    v56 = k + 56
    v57 = k + 57
    v58 = k + 58
    v59 = k + 59
    v60 = k + 60
    v61 = k + 61
    v62 = k + 62
    v63 = k + 63
    v64 = k + 64
    v65 = k + 65
    v66 = k + 66
    v67 = k + 67
    v68 = k + 68
    v69 = k + 69
    v70 = k + 70
    v71 = k + 71
    v72 = k + 72
    v73 = k + 73
    v74 = k + 74
    v75 = k + 75
    v76 = k + 76
    v77 = k + 77
    v78 = k + 78
    v79 = k + 79
    v80 = k + 80
    v81 = k + 81
    v82 = k + 82
    v83 = k + 83
    v84 = k + 84
    v85 = k + 85
    v86 = k + 86
    v87 = k + 87
    v88 = k + 88
    v89 = k + 89
    v90 = k + 90
    v91 = k + 91
    v92 = k + 92
    v93 = k + 93
    v94 = k + 94
    v95 = k + 95
    v96 = k + 96
    v97 = k + 97
    v98 = k + 98
    v99 = k + 99
    v100 = k + 100
    v101 = k + 101
    v102 = k + 102
    v103 = k + 103
    v104 = k + 104
    v105 = k + 105
    v106 = k + 106
    v107 = k + 107
    v108 = k + 108
    v109 = k + 109
    v110 = k + 110
    v111 = k + 111
    v112 = k + 112
    v113 = k + 113
    v114 = k + 114
    v115 = k + 115
    v116 = k + 116
    v117 = k + 117
    v118 = k + 118
    v119 = k + 119
    v120 = k + 120
    v121 = k + 121
    v122 = k + 122
    v123 = k + 123
    v124 = k + 124
    v125 = k + 125
    v126 = k + 126
    v127 = k + 127
    v128 = k + 128
    v129 = k + 129
    v130 = k + 130
    v131 = k + 131
    v132 = k + 132
    v133 = k + 133
    v134 = k + 134
    v135 = k + 135
    v136 = k + 136
    v137 = k + 137
    v138 = k + 138
    v139 = k + 139
    yield k if k < 0
    @xs.each { |x| blk.call(x * k) }
    c = Child.new(k) { |x| x + 100 }
    p c.got
    v0 + v1 + v2 + v3 + v4 + v5 + v6 + v7 + v8 + v9 + v10 + v11 + v12 + v13 + v14 + v15 + v16 + v17 + v18 + v19 + v20 + v21 + v22 + v23 + v24 + v25 + v26 + v27 + v28 + v29 + v30 + v31 + v32 + v33 + v34 + v35 + v36 + v37 + v38 + v39 + v40 + v41 + v42 + v43 + v44 + v45 + v46 + v47 + v48 + v49 + v50 + v51 + v52 + v53 + v54 + v55 + v56 + v57 + v58 + v59 + v60 + v61 + v62 + v63 + v64 + v65 + v66 + v67 + v68 + v69 + v70 + v71 + v72 + v73 + v74 + v75 + v76 + v77 + v78 + v79 + v80 + v81 + v82 + v83 + v84 + v85 + v86 + v87 + v88 + v89 + v90 + v91 + v92 + v93 + v94 + v95 + v96 + v97 + v98 + v99 + v100 + v101 + v102 + v103 + v104 + v105 + v106 + v107 + v108 + v109 + v110 + v111 + v112 + v113 + v114 + v115 + v116 + v117 + v118 + v119 + v120 + v121 + v122 + v123 + v124 + v125 + v126 + v127 + v128 + v129 + v130 + v131 + v132 + v133 + v134 + v135 + v136 + v137 + v138 + v139
  end
end
b = Big.new([1, 2])
p b.each_many(1) { |v| p v }

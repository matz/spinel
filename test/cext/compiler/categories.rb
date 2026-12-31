require_relative "categories"

Warning[:deprecated] = false
Warning[:experimental] = true
Warning[:performance] = false
Categories.emit(1)
Warning[:deprecated] = true
Warning[:experimental] = false
Warning[:performance] = true
Categories.emit(2)

# required ahead of the classes that read these
DMCN_LIB_NAMES = %i[la lb].freeze
DMCN_LIB_KEY = "libkey"
module DmcnLib
  FIELDS = { width: 3, height: 4 }.freeze
  PREFIX = "pf"
  module Inner
    DEEP = :deep
  end
end

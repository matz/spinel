module Kit
  class Token < Mid
    LIMIT = STEP + 1

    def size = super + 1
  end
end

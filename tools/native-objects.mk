.DELETE_ON_ERROR:
.DEFAULT_GOAL := all
OBJECTS := $(addprefix $(OBJDIR)/,$(SOURCES:.c=.o))
.PHONY: all
all: $(OBJECTS)
$(OBJDIR)/%.o: %.c tools/native-objects.mk
	@mkdir -p $(dir $@)
	@echo "CC $<"
	@$(CC) $(NATIVE_FLAGS) $(if $(filter src/dados.c,$<),-D_FILE_OFFSET_BITS=64) -MD -MP -MF $(@:.o=.d) -c $< -o $@
-include $(OBJECTS:.o=.d)

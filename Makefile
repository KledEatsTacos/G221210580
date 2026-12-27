# İşletim Sistemleri Projesi - Makefile
#
#   make            programı derler
#   make test       kısa doğruluk testlerini çalıştırır
#   make tsan       ThreadSanitizer ile yarış durumu denetimi yapar
#   make deneyler   bütün deneyleri çalıştırır (her biri 60 sn, sırayla)
#   make -j7 deneyler   aynı deneyleri eşzamanlı çalıştırır
#   make clean      üretilen dosyaları siler

CC      := gcc
CFLAGS  := -std=c11 -D_GNU_SOURCE -O2 -g -Wall -Wextra -Wshadow -pthread -Isrc
LDFLAGS := -pthread
TARGET  := uretici_tuketici
BUILD   := build

SRCS := $(wildcard src/*.c) $(wildcard src/common/*.c)
OBJS := $(SRCS:src/%.c=$(BUILD)/%.o)
DEPS := $(OBJS:.o=.d)

DENEYLER := deney1 deney2 deney3 deney3_sirali deney4 deney5 ek_tampon_kilitlenmesi
RESULTS  := results

.PHONY: all test tsan deneyler clean $(DENEYLER)

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $@ $^

# -MMD: başlık dosyası bağımlılıkları otomatik üretilir.
$(BUILD)/%.o: src/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -MMD -MP -c -o $@ $<

test: $(TARGET)
	sh tests/test.sh ./$(TARGET)

tsan: $(TARGET)_tsan
	sh tests/tsan.sh ./$(TARGET)_tsan

$(TARGET)_tsan: $(SRCS)
	$(CC) $(CFLAGS) -O1 -fsanitize=thread -o $@ $(SRCS)

# Her deney kendi terminal çıktısını, günlüğünü ve CSV satırını üretir.
$(DENEYLER): $(TARGET)
	@mkdir -p $(RESULTS)
	@rm -f $(RESULTS)/$@.csv
	./$(TARGET) configs/$@.cfg -l $(RESULTS)/$@.log -c $(RESULTS)/$@.csv > $(RESULTS)/$@.txt

deneyler: $(DENEYLER)
	@head -1 $(RESULTS)/deney1.csv > $(RESULTS)/ozet.csv
	@for d in $(DENEYLER); do tail -n 1 $(RESULTS)/$$d.csv; done >> $(RESULTS)/ozet.csv
	@cat $(RESULTS)/ozet.csv

clean:
	rm -rf $(BUILD) $(TARGET) $(TARGET)_tsan

-include $(DEPS)

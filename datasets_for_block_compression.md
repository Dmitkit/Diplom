# Датасеты и трейсы для тестирования блочного сжатия

**Дата проверки ссылок:** 14.11.2026.  
**Размеры** — ориентировочные (округлены, часто это compressed size; точный размер виден на странице).  
**Ничего не скачивалось** — только проверялись страницы и доступность файлов.

Обозначения:

- **payload** — внутри реальные байты данных (текст, строки БД, пакеты, веса), а не только описание/статистика.
- **metadata** — трейс содержит времена, ID, размеры запросов, но не содержимое payload.
- **AUP / credential** — нужна регистрация, принятие условий или научный доступ.
- **RDBMS** — дамп/снимок реляционной БД.

> Важно: публичные трейсы ЦОД почти всегда являются **metadata traces** (времена, ID, ресурсы), а не payload запросов. Для сжатия именно данных берите SQL-дампы, логи, pcap и веса. Это отмечено в таблицах.

---

## 0. Быстрый набор: что взять в первую очередь

| # | Датасет | Зачем | Объём | Ссылка |
|---|---------|-------|-------|--------|
| 1 | **Silesia** | классический смешанный корпус: текст, БД, DICOM, бинарники, XML | ~212 MB, 12 файлов | [страница](https://mattmahoney.net/dc/silesia.html) · [zip 67 MB](https://mattmahoney.net/dc/silesia.zip) · [GitHub-зеркало](https://github.com/MiloszKrajewski/SilesiaCorpus) |
| 2 | **enwik9** | большой чистый текст для block/LZ/PPM-тестов | ~1 GB | [Matt Mahoney](https://mattmahoney.net/dc/textdata.html) · [zip](https://mattmahoney.net/dc/enwik9.zip) · [Hutter Prize](http://prize.hutter1.net/) |
| 3 | **Gemma-2-9B (F32)** | редкий официальный LLM в fp32 | ~35 GB | [HF](https://huggingface.co/google/gemma-2-9b/tree/main) |
| 4 | **DeepSeek-V2-Lite-Chat-fp32** | DeepSeek в fp32 (community conversion) | ~59 GB | [HF](https://huggingface.co/tianjun/DeepSeek-V2-Lite-Chat-fp32/tree/main) |
| 5 | **RealVisXL_V5.0_FP64** | реальные fp64-веса (community, SDXL) | ~26 GB | [HF](https://huggingface.co/ford442/RealVisXL_V5.0_FP64/tree/main) |
| 6 | **SDRBench** | научные f32/f64-массивы, включая 16–44 GB double | 60 MB – 106 GB на датасет | [сайт](https://sdrbench.github.io/datasets.html) · [HF mirror](https://huggingface.co/datasets/sdrbench) |
| 7 | **MusicBrainz full dump** | настоящий PostgreSQL-дамп большой БД | ~7 GB (main) + ~16 GB (edit) | [directory](https://data.metabrainz.org/pub/musicbrainz/data/fullexport/) |
| 8 | **Wikimedia SQL dumps** | реальные MySQL INSERT-дампы таблиц | 2.4–7.2 GB на таблицу | [enwiki latest](https://dumps.wikimedia.org/enwiki/latest/) |
| 9 | **Loghub** | реальные логи HDFS/Spark/Windows/Thunderbird | 1.5–30 GB на лог | [GitHub](https://github.com/logpai/loghub) · [Zenodo](https://zenodo.org/records/8196385) |
| 10 | **MAWI** | настоящие pcap с магистрального линка | 15-мин сэмплы, сотни MB–GB | [архив](https://mawi.wide.ad.jp/mawi/) |
| 11 | **Azure Public Dataset V2** | табличный трейс ЦОД | 156 GB compressed | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetV2.md) |
| 12 | **Twitter cache trace** | огромный трейс кэша (key/value sizes) | 2.8 TB compressed / 14 TB raw | [GitHub](https://github.com/twitter/cache-trace) |

---

## 1. Silesia и классические корпуса

### 1.1 Silesia

Оригинальный сайт `sun.aei.polsl.pl` сейчас недоступен; рабочие зеркала — Matt Mahoney и GitHub.

| Датасет | Что внутри | Объём | Формат | Ссылки |
|---------|------------|-------|--------|--------|
| **Silesia** | 12 файлов: английская проза, UNIX-бинарники, DICOM, химическая БД, DLL, польский PDF, исходники, каталог звёзд, словарь, XML | 211 938 580 B (~212 MB) | zip / отдельные файлы | [страница + бенчмарк](https://mattmahoney.net/dc/silesia.html) · [silesia.zip (67 MB)](https://mattmahoney.net/dc/silesia.zip) · [GitHub](https://github.com/MiloszKrajewski/SilesiaCorpus) |

Отдельные файлы (удобно брать по одному и резать на блоки):

| Файл | Размер, B | Тип | Ссылка |
|------|-----------|-----|--------|
| dickens | 10 192 446 | английская проза, ASCII | [dickens.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/dickens.zip) |
| mozilla | 51 220 480 | UNIX executables, tar | [mozilla.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/mozilla.zip) |
| mr | 9 970 564 | 3-D MRI, DICOM | [mr.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/mr.zip) |
| nci | 33 553 445 | химическая БД, текст | [nci.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/nci.zip) |
| ooffice | 6 152 192 | Windows DLL | [ooffice.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/ooffice.zip) |
| osdb | 10 085 684 | БД, синтетические бинарные данные | [osdb.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/osdb.zip) |
| reymont | 6 627 202 | польский текст, PDF | [reymont.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/reymont.zip) |
| samba | 21 606 400 | исходники + графика, tar | [samba.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/samba.zip) |
| sao | 7 251 944 | астрономическая БД, binary | [sao.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/sao.zip) |
| webster | 41 458 703 | английский словарь, HTML | [webster.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/webster.zip) |
| x-ray | 8 474 240 | 16-bit grayscale, DICOM | [x-ray.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/x-ray.zip) |
| xml | 5 345 280 | XML, tar | [xml.zip](https://github.com/MiloszKrajewski/SilesiaCorpus/raw/master/xml.zip) |

### 1.2 Другие классические корпуса

| Датасет | Что внутри | Объём | Ссылки | Примечание |
|---------|------------|-------|--------|------------|
| **enwik8** | 100 MB XML-текста Wikipedia | 100 MB | [Matt Mahoney](https://mattmahoney.net/dc/textdata.html) · [zip](https://mattmahoney.net/dc/enwik8.zip) | удобно для быстрых прогонов |
| **enwik9** | 1 GB XML-текста Wikipedia | ~1 GB | [zip](https://mattmahoney.net/dc/enwik9.zip) · [Hutter Prize](http://prize.hutter1.net/) | стандартный текст для LZ/PPM |
| **10GB Compression Benchmark** | 10 GB текстового корпуса | ~10 GB | [страница](https://mattmahoney.net/dc/10gb.html) | уже большой, но ещё скачиваемый |
| **Pizza&Chili** | SOURCES, PITCHES, PROTEINS, DNA, ENGLISH, XML | ~4.36 GB total | [корпус](http://pizzachili.dcc.uchile.cl/) · [описание](http://pizzachili.dcc.uchile.cl/texts.html) | 6 разных типов данных; английский — 2.21 GB, proteins — 1.18 GB |
| **Canterbury** | классический маленький корпус | ~2.9 MB | [сайт](https://corpus.canterbury.ac.nz/) | только sanity-check; сайт иногда отдаёт 403 ботам |
| **Calgary** | классический маленький корпус | ~3.1 MB | [описание](https://www.data-compression.info/Corpora/CalgaryCorpus/) | только sanity-check |
| **lzbench** | harness + наборы Silesia/enwik8 и др. | зависит от корпуса | [GitHub](https://github.com/inikep/lzbench) | не датасет, а удобный бенчмарк-раннер |
| **Silesia Open Source Compression Benchmark** | таблица результатов по Silesia | — | [страница](https://mattmahoney.net/dc/silesia.html) | обновляется, есть результаты 2026 г. |

---

## 2. Веса LLM и моделей

### 2.1 Что важно знать про dtype

- Официальные **Qwen, DeepSeek, Llama, Mistral** в основном выложены в **BF16/FP16**, не в FP32.
- Официальные **Gemma-2 9B/27B** — редкий случай: на HF они лежат в **F32** (страница модели показывает `Tensor type F32`).
- **FP64-LLM** практически не существует. Найден один реальный community-чекпоинт в F64 (`RealVisXL_V5.0_FP64`, SDXL-архитектура). Для настоящих fp64-потоков лучше брать научные массивы (SDRBench) и матрицы (SuiteSparse).
- У community-конверсий в FP32 проверяйте model card: это может быть fine-tune, а не базовая модель.
- Прямая ссылка на файл: `https://huggingface.co/<repo>/resolve/main/<filename>`; список всех shard'ов и размеров — на странице `tree/main`.
- В `*.safetensors` сначала идёт JSON-заголовок, потом сырые байты тензоров. Для «чистых» block-тестов лучше извлекать тензоры через `safetensors`/numpy, иначе в блоки попадёт заголовок.

### 2.2 Официальные FP32-модели

| Модель | Параметры | dtype | Объём весов | Ссылка | Примечание |
|--------|-----------|-------|-------------|--------|------------|
| **GPT-2** | 137 M | F32 | ~548 MB | [tree](https://huggingface.co/openai-community/gpt2/tree/main) · [model.safetensors](https://huggingface.co/openai-community/gpt2/resolve/main/model.safetensors) | — |
| **GPT-2 XL** | 1.61 B | F32 | ~6.1 GB | [tree](https://huggingface.co/openai-community/gpt2-xl/tree/main) · [model.safetensors](https://huggingface.co/openai-community/gpt2-xl/resolve/main/model.safetensors) | — |
| **BERT-base-uncased** | 110 M | F32 | ~440 MB | [tree](https://huggingface.co/google-bert/bert-base-uncased/tree/main) · [model.safetensors](https://huggingface.co/google-bert/bert-base-uncased/resolve/main/model.safetensors) | — |
| **DistilBERT-base-uncased** | 67 M | F32 | ~268 MB | [tree](https://huggingface.co/distilbert/distilbert-base-uncased/tree/main) | — |
| **RoBERTa-large** | 355 M | F32 | ~1.4 GB | [tree](https://huggingface.co/FacebookAI/roberta-large/tree/main) | — |
| **T5-small** | 60.5 M | F32 | ~242 MB | [tree](https://huggingface.co/google-t5/t5-small/tree/main) | — |
| **T5-3B** | 2.85 B | F32 | ~10.9 GB | [tree](https://huggingface.co/google-t5/t5-3b/tree/main) · [model.safetensors](https://huggingface.co/google-t5/t5-3b/resolve/main/model.safetensors) | — |
| **XLNet-large-cased** | 340 M | F32 | ~1.3 GB | [tree](https://huggingface.co/xlnet/xlnet-large-cased/tree/main) | — |
| **ESM-2 650M** | 652 M | F32 | ~2.5 GB | [tree](https://huggingface.co/facebook/esm2_t33_650M_UR50D/tree/main) | белок-языковая модель, scientific |
| **Gemma-2-9B** | 9.24 B | **F32** | ~35 GB | [tree](https://huggingface.co/google/gemma-2-9b/tree/main) | gated, нужно принять лицензию Google |
| **Gemma-2-27B** | 27.2 B | **F32** | ~101 GB | [tree](https://huggingface.co/google/gemma-2-27b/tree/main) | gated; один из самых больших официальных F32 |

### 2.3 Community FP32-конверсии популярных моделей

| Модель | Параметры | dtype | Объём весов | Ссылка | Примечание |
|--------|-----------|-------|-------------|--------|------------|
| **DeepSeek-V2-Lite-Chat-fp32** | 15.7 B | F32 | ~59 GB | [HF](https://huggingface.co/tianjun/DeepSeek-V2-Lite-Chat-fp32/tree/main) | хороший «настоящий DeepSeek» в fp32 |
| **Mistral-7B-v0.1-fp32** | 7.24 B | F32 | ~27 GB | [HF](https://huggingface.co/TeeZee/Mistral-7B-v0.1-fp32/tree/main) | базовая Mistral, не instruct |
| **Qwen3-8B-NT-Code-fp32** | 8.19 B | F32 | ~31 GB | [HF](https://huggingface.co/Siye01/Qwen3-8B-NT-Code-fp32/tree/main) | fine-tune Qwen3-8B, но веса полные |
| **Llama2-7b-fp32** | ~6.7 B | F32 | ~25 GB | [HF](https://huggingface.co/hyxcl/llama2-7b-fp32/tree/main) | формат NeMo `.nemo`, не safetensors |

### 2.4 Официальные BF16/FP16-модели (тоже реальные веса, не генерация)

| Модель | Параметры | dtype | Объём весов | Ссылка | Примечание |
|--------|-----------|-------|-------------|--------|------------|
| **Qwen2.5-7B-Instruct** | 7.62 B | BF16 | ~14.2 GB | [HF](https://huggingface.co/Qwen/Qwen2.5-7B-Instruct/tree/main) | 4 shard-файла |
| **Qwen3-8B** | 8.19 B | BF16 | ~15.6 GB | [HF](https://huggingface.co/Qwen/Qwen3-8B/tree/main) | 5 shards |
| **Qwen2.5-32B-Instruct** | 32.8 B | BF16 | ~61 GB | [HF](https://huggingface.co/Qwen/Qwen2.5-32B-Instruct/tree/main) | крупный Qwen |
| **DeepSeek-V2-Lite** | 15.7 B | BF16 | ~30 GB | [HF](https://huggingface.co/deepseek-ai/DeepSeek-V2-Lite/tree/main) | MoE |
| **DeepSeek-R1-Distill-Qwen-7B** | 7.62 B | BF16 | ~14.2 GB | [HF](https://huggingface.co/deepseek-ai/DeepSeek-R1-Distill-Qwen-7B/tree/main) | distill |
| **DeepSeek-V3** | 671 B (MoE) | FP8 + BF16 | ~641 GB | [HF](https://huggingface.co/deepseek-ai/DeepSeek-V3/tree/main) | 163 файла, очень большой |
| **Llama-3.1-8B** | 8.03 B | BF16 | ~15.3 GB | [HF](https://huggingface.co/meta-llama/Llama-3.1-8B/tree/main) | gated |
| **Llama-3.1-70B** | 70.6 B | BF16 | ~131 GB | [HF](https://huggingface.co/meta-llama/Llama-3.1-70B/tree/main) | gated |
| **Mistral-7B-v0.1** | 7.24 B | BF16 | ~14.5 GB | [HF](https://huggingface.co/mistralai/Mistral-7B-v0.1/tree/main) | базовая |
| **Phi-3-mini-4k-instruct** | 3.82 B | BF16 | ~7.6 GB | [HF](https://huggingface.co/microsoft/Phi-3-mini-4k-instruct/tree/main) | компактная |
| **Falcon-7B** | 7.22 B | BF16 | ~14.4 GB | [HF](https://huggingface.co/tiiuae/falcon-7b/tree/main) | — |
| **Yi-6B** | 6.06 B | BF16 | ~12.1 GB | [HF](https://huggingface.co/01-ai/Yi-6B/tree/main) | — |
| **GPT-NeoX-20B** | 20.5 B | FP16 | ~41 GB | [HF](https://huggingface.co/EleutherAI/gpt-neox-20b/tree/main) | — |
| **BLOOM-560m** | 559 M | FP16 | ~1.1 GB | [HF](https://huggingface.co/bigscience/bloom-560m/tree/main) | маленький |
| **OPT-1.3B** | 1.3 B | FP16 | ~2.6 GB | [HF](https://huggingface.co/facebook/opt-1.3b/tree/main) | — |
| **Llama-2-7b-hf** | 6.74 B | FP16 | ~13.5 GB | [HF](https://huggingface.co/meta-llama/Llama-2-7b-hf/tree/main) | gated |

### 2.5 FP64-веса

| Модель | Параметры | dtype | Объём | Ссылка | Примечание |
|--------|-----------|-------|-------|--------|------------|
| **RealVisXL_V5.0_FP64** | 2.57 B | **F64** | ~26 GB | [HF](https://huggingface.co/ford442/RealVisXL_V5.0_FP64/tree/main) | community-конверсия SDXL; реальные `*.safetensors` в F64 |

> Если нужен именно fp64-поток, а не картинки: **SDRBench** (`.f64`/`.d64`) и **SuiteSparse** (double-precision matrices) дадут более честную нагрузку, чем «fp64-LLM», которых почти нет.  
> Если очень нужен именно fp64-поток для LLM, можно взять реальные F32-веса (Gemma/DeepSeek) и привести их к F64; это останутся настоящие веса, но уже преобразованные, а не нативный fp64-релиз.

Полезные поисковые ссылки HF:

- [модели с `fp32` в названии](https://huggingface.co/models?search=fp32)
- [модели с `fp64` в названии](https://huggingface.co/models?search=fp64)
- [все модели по скачиваниям](https://huggingface.co/models?sort=downloads)

---

## 3. Трейсы ЦОД

### 3.1 Облачные/кластерные workload-трейсы

| Датасет | Что внутри | Объём | Формат | Ссылки | Payload? |
|---------|------------|-------|--------|--------|----------|
| **Azure VM Trace 2017 (V1)** | ~2M VM, 1.25B CPU-измерений | 117 GB raw / 78.5 GB compressed, 128 файлов | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetV1.md) · [links.txt](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetV1Links.txt) | metadata |
| **Azure VM Trace 2019 (V2)** | ~2.7M VM, 1.94B CPU-измерений | 235 GB raw / 156 GB compressed, 198 файлов | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetV2.md) · [links.txt](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetLinksV2.txt) | metadata |
| **Azure Functions 2019** | invocations per minute, execution time, memory | ~143 MB tar.xz | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureFunctionsDataset2019.md) · [direct](https://github.com/Azure/AzurePublicDataset/releases/download/dataset-functions-2019/azurefunctions_dataset2019_azurefunctions-dataset2019.tar.xz) | metadata |
| **Azure Functions Blob 2020** | blob accesses | см. страницу | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureFunctionsBlobDataset2020.md) | metadata |
| **Azure LLM Inference 2023** | context/output tokens, timestamps | ~320 KB + ~719 KB CSV | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureLLMInferenceDataset2023.md) · [code](https://github.com/Azure/AzurePublicDataset/raw/master/data/AzureLLMInferenceTrace_code.csv) · [conv](https://github.com/Azure/AzurePublicDataset/raw/master/data/AzureLLMInferenceTrace_conv.csv) | metadata (нет текста промптов) |
| **Azure LLM Inference 2024** | 1 неделя, context/output tokens | 692 MB + 1.14 GB CSV | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureLLMInferenceDataset2024.md) · [code](https://github.com/Azure/AzurePublicDataset/releases/download/dataset-llm-2024/AzureLLMInferenceTrace_code_1week.csv) · [conv](https://github.com/Azure/AzurePublicDataset/releases/download/dataset-llm-2024/AzureLLMInferenceTrace_conv_1week.csv) | metadata |
| **Azure LMM Inference 2025** | images + input/output tokens | см. страницу | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureLMMInferenceDataset2025.md) | metadata |
| **GitHub Copilot Agent 2026** | ~301K сессий, 1.19M turns, tool calls, cache | см. страницу | JSON/CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/GitHubCopilotCodingAgentDataset2026.md) | metadata |
| **Azure Packing 2020** | VM requests, lifetime, resources | ~53 MB zip | SQLite | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureTracesForPacking2020.md) · [direct](https://github.com/Azure/AzurePublicDataset/releases/download/dataset-packing-2020/azurevmallocation_dataset2020_AzurePackingTraceV1.zip) | metadata |
| **Azure VM Noise 2024** | повторные benchmark-замеры 483 дня | см. страницу | CSV | [docs](https://github.com/Azure/AzurePublicDataset/blob/master/AzureVMNoiseDataset2024.md) | metadata |
| **Google Cluster 2011** | 29 дней, ~12.5k машин, task/job events + usage | ~41 GB compressed | CSV/таблицы | [GitHub](https://github.com/google/cluster-data) · [описание](https://github.com/google/cluster-data/blob/master/ClusterData2011_2.md) | metadata |
| **Google Cluster 2019** | 8 Borg cells, май 2019 | ~2.4 TiB compressed | BigQuery | [описание](https://github.com/google/cluster-data/blob/master/ClusterData2019.md) | metadata; только BigQuery |
| **Alibaba Cluster 2018** | ~4000 машин, 8 дней, DAG задач | 48 GB tar.gz / 280 GB raw | CSV | [GitHub](https://github.com/alibaba/clusterdata) | metadata |
| **Alibaba GPU 2020** | 6500+ GPU, 2 месяца, MLaaS | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-gpu-v2020) | metadata |
| **Alibaba Microservices 2021** | 20k+ микросервисов, 12 ч, call graph | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-microservices-v2021) | metadata |
| **Alibaba GPU 2023** | 6200+ GPU, гетерогенный кластер | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-gpu-v2023) | metadata |
| **Alibaba GPU 2025** | 150+ inference-сервисов, 20k+ instances, DLRM | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-gpu-v2025) | metadata |
| **Alibaba GPU 2026** | 155k GPU, 37.7k серверов, 6 месяцев | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-gpu-v2026) | metadata |
| **Alibaba MaaS 2026** | production LLM inference, 6 месяцев | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-v2026-maas) | metadata |
| **Alibaba GenAI 2026** | stable diffusion serving, 3 уровня | см. страницу | CSV | [GitHub](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-v2026-GenAI) | metadata |
| **Microsoft Philly** | 117k DNN training jobs, 2017 | 6.6 GB raw / 0.98 GB compressed | JSON | [GitHub](https://github.com/msr-fiddle/philly-traces) | metadata |
| **Twitter cache trace** | 54 кластера, 1 неделя, key/value sizes, TTL, op | 2.8 TB compressed / 14 TB raw | zstd text | [GitHub](https://github.com/twitter/cache-trace) · [CMU FTP](https://ftp.pdl.cmu.edu/pub/datasets/twemcacheWorkload/open_source) · [SNIA](http://iotta.snia.org/tracetypes/17) | metadata (ключи анонимизированы, значений нет) |

### 3.2 Storage / HPC / observability-трейсы

| Датасет | Что внутри | Объём | Формат | Ссылки | Payload? |
|---------|------------|-------|--------|--------|----------|
| **SNIA IOTTA** | block I/O, parallel I/O, cache, storage traces | разные, от MB до TB | разные | [каталог](https://iotta.snia.org/traces) · [block I/O](https://iotta.snia.org/traces/block-io) | metadata (LBA, op, size) |
| **UMass Storage** | OLTP Application I/O, Search Engine I/O | 7.6–34 MB на файл | `.spc.bz2` | [Storage](https://traces.cs.umass.edu/docs/traces/storage/) | metadata |
| **UMass Network** | network traces | см. каталог | разные | [Network](https://traces.cs.umass.edu/docs/traces/network/) | зависит от трейса |
| **Bitbrains (GWA-T-12)** | VM workload traces | см. страницу | CSV | [GWA](http://gwa.ewi.tudelft.nl/datasets/gwa-t-12-bitbrains) | metadata |
| **Parallel Workloads Archive** | HPC workload logs (30+ архивов) | MB–GB | разные | [сайт](https://www.cs.huji.ac.il/labs/parallel/workload/) | metadata |
| **Grid Workloads Archive** | grid workload traces | MB–GB | разные | [сайт](https://gwa.ewi.tudelft.nl/) | metadata |
| **Nezha** | microservice traces/logs, RCA | см. страницу | разные | [GitHub](https://github.com/IntelligentDDS/Nezha) | зависит от датасета |
| **GAIA** | AIOps logs/metrics/traces | см. страницу | разные | [GitHub](https://github.com/CloudWise-OpenSource/GAIA-DataSet) | зависит от датасета |

> **Вывод по ЦОД:** если нужны именно байты данных, а не event-таблицы, используйте разделы 4–6 (SQL-дампы, логи, pcap, веса). Трейсы ЦОД хорошо подходят для сжатия табличных/временных рядов и для проверки block-компрессоров на «реалистичных» числовых колонках.

### 3.3 Блочные I/O-трейсы: payload или только metadata?

| Трейс | Что содержит | Payload? |
|-------|--------------|----------|
| **SNIA IOTTA (block I/O)** | timestamp, LBA/offset, length, opcode, latency | **нет, только metadata** |
| **UMass Storage (SPC traces)** | timestamp, LBA, size, opcode | **нет, только metadata** |
| **Twitter cache trace** | timestamp, anonymized key, key size, value size, op, TTL | **нет**: значений (value) в трейсе нет |
| **Azure / Google / Alibaba / Philly** | event/resource metadata: времена, ID, ресурсы | **нет, metadata** |
| **Azure LLM traces** | context/output token counts, timestamps | **нет**: текст промптов не публикуется |
| **Loghub** | строки логов | **да**, но это не block I/O trace |
| **Silesia** | байты файлов | **да**, но это не trace |
| **SQL-дампы (MusicBrainz, Wikimedia)** | строки таблиц | **да**, но это не block I/O trace |
| **PCAP (MAWI, CIC, UNSW)** | байты пакетов | **да**, но сохранность payload зависит от набора и анонимизации |

Терминологически **block I/O trace** — это журнал запросов к блокам (LBA/offset/length/op/time), поэтому он почти всегда **metadata**, а не сами блоки. Если нужны именно байты блоков, это уже **disk image / snapshot**, а не trace. Публичные образы дисков (например, forensics-коллекции) обычно обезличены или синтетические; сырые пользовательские данные в открытый доступ почти не выкладывают.

---

## 4. Снимки БД и RDBMS-данные

### 4.1 Крупные реальные дампы

| Датасет | Что внутри | Объём | Формат | Ссылки | Примечание |
|---------|------------|-------|--------|--------|------------|
| **MusicBrainz full export** | вся музыкальная БД: артисты, релизы, треки, связи | ~7 GB main + ~16 GB edit | PostgreSQL COPY, `.tar.bz2` | [directory](https://data.metabrainz.org/pub/musicbrainz/data/fullexport/) · [LATEST](https://data.metabrainz.org/pub/musicbrainz/data/fullexport/LATEST) | лучший «настоящий» PostgreSQL-дамп |
| **Wikimedia SQL dumps** | таблицы MySQL: page, pagelinks, categorylinks, externallinks, change_tag | 2.4–7.2 GB на таблицу | MySQL INSERT `.sql.gz` | [enwiki latest](https://dumps.wikimedia.org/enwiki/latest/) · [pagelinks 7.2 GB](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pagelinks.sql.gz) · [page 2.4 GB](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-page.sql.gz) · [categorylinks 2.6 GB](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-categorylinks.sql.gz) · [externallinks 5.0 GB](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-externallinks.sql.gz) · [change_tag 6.5 GB](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-change_tag.sql.gz) | отличный RDBMS-текст для block-тестов |
| **Wikimedia XML dump** | полный текст статей | ~27 GB | XML `.bz2` | [pages-articles](https://dumps.wikimedia.org/enwiki/latest/enwiki-latest-pages-articles.xml.bz2) | не SQL, но реальные данные |
| **Stack Exchange Data Dump** | все сайты сети, Posts/Users/Votes/Comments | 92.3 GB | 7z + XML | [Internet Archive](https://archive.org/details/stackexchange) | огромный, хорошо сжимается |
| **Open Library dumps** | editions/works/authors + revisions | ~29.6 GB complete | TSV + JSON | [dumps](https://openlibrary.org/developers/dumps) | реальные библиографические записи |
| **DoltHub databases** | versioned SQL-базы | от MB до десятков GB | Dolt/SQL | [nyc-taxi](https://www.dolthub.com/repositories/dolthub/nyc-taxi) · [wikipedia](https://www.dolthub.com/repositories/dolthub/wikipedia) · [employees](https://www.dolthub.com/repositories/dolthub/employees) · [us-jails](https://www.dolthub.com/repositories/dolthub/us-jails) | `dolt clone`, настоящие таблицы |
| **ClickHouse example datasets** | NYC taxi, UK price paid, cell towers, Wikipedia и др. | GB–сотни GB | CSV/Parquet/Native | [docs](https://clickhouse.com/docs/getting-started/example-datasets) | реальные данные, удобно грузить в СУБД |

### 4.2 Сэмплы БД и большие табличные выгрузки

| Датасет | Что внутри | Объём | Формат | Ссылки | Примечание |
|---------|------------|-------|--------|--------|------------|
| **MySQL employees sample DB** | 300k сотрудников, 2.8M зарплат | 167 MB export | SQL | [GitHub](https://github.com/datacharmer/test_db) | классический OLTP-сэмпл |
| **SQL Server WideWorldImporters** | OLTP + DW демо-БД | 121 MB `.bak` | `.bak` | [release](https://github.com/microsoft/sql-server-samples/releases/tag/wide-world-importers-v1.0) · [Full.bak](https://github.com/microsoft/sql-server-samples/releases/download/wide-world-importers-v1.0/WideWorldImporters-Full.bak) | настоящий MDF внутри |
| **AdventureWorks** | OLTP/DW sample | ~200–300 MB | `.bak` | [Microsoft docs](https://learn.microsoft.com/en-us/sql/samples/adventureworks-install-configure) | SQL Server |
| **Oracle sample schemas** | HR, OE, SH, PM, IX и др. | несколько MB | SQL | [GitHub](https://github.com/oracle-samples/db-sample-schemas) | только sanity |
| **Sakila** | DVD rental | ~1 MB | SQL/SQLite | [MySQL docs](https://dev.mysql.com/doc/sakila/en/) · [SQLite на Kaggle](https://www.kaggle.com/datasets/atanaskanev/sqlite-sakila-sample-database) | маленькая |
| **Pagila** | PostgreSQL DVD rental | ~1 MB | SQL | [GitHub](https://github.com/devrimgunduz/pagila) | маленькая |
| **Chinook** | цифровой магазин | ~1 MB | SQL/SQLite | [GitHub](https://github.com/lerocha/chinook-database) | маленькая |
| **IMDb datasets** | 7 TSV-файлов: titles, names, ratings, crew, principals | ~2.0 GB gz | TSV `.gz` | [datasets.imdbws.com](https://datasets.imdbws.com/) | реальные строки, можно грузить в БД |
| **NYC TLC trip data** | yellow/green/FHV/HVFHV поездки, месяцы с 2009 | сотни GB | Parquet | [TLC](https://www.nyc.gov/site/tlc/about/tlc-trip-record-data.page) | отличный большой табличный корпус |
| **CMS Open Payments** | платежи врачам/больницам | десятки GB | CSV | [Open Payments](https://openpaymentsdata.cms.gov/) | реальные финансовые записи |
| **GDELT** | глобальные новостные события | TB+ | CSV | [GDELT](https://www.gdeltproject.org/data.html) | очень большой |
| **OpenAlex snapshot** | 626M scholarly records | ~745 GB gz JSONL / ~770 GB Parquet | JSONL/Parquet | [docs](https://docs.openalex.org/download-all-data/openalex-snapshot) | S3, без аккаунта |
| **PubMed baseline** | citations/abstracts | ~30 GB | XML `.gz` | [NCBI FTP](https://ftp.ncbi.nlm.nih.gov/pubmed/baseline/) | реальный текст + метаданные |
| **Wikidata dump** | все сущности | ~130 GB | JSON `.bz2` | [Wikidata](https://www.wikidata.org/wiki/Wikidata:Database_download) | JSON-строки, отлично для block-тестов |
| **Crossref public data file** | метаданные всех DOI | сотни GB | JSON | [Crossref docs](https://www.crossref.org/documentation/retrieve-metadata/) | annual public data file |
| **MIMIC-IV** | ICU-данные, таблицы | ~7 GB | CSV | [PhysioNet](https://physionet.org/content/mimiciv/) | нужен credential + training |
| **eICU-CRD** | ICU-данные | ~2 GB | CSV | [PhysioNet](https://physionet.org/content/eicu-crd/) | нужен credential |
| **Kaggle: English Wikipedia SQLite** | статьи Wikipedia в SQLite | 19.97 GB | SQLite | [Kaggle](https://www.kaggle.com/datasets/jkkphys/english-wikipedia-articles-20170820-sqlite) | готовый бинарный файл БД |
| **Kaggle: Wikipedia dumps in SQLite** | markdown-like Wikipedia | 60.68 GB | SQLite | [Kaggle](https://www.kaggle.com/datasets/segfall/markdownlike-wikipedia-dumps-in-sqlite) | большой SQLite |
| **Kaggle: Meta Kaggle** | метаданные Kaggle | 61.8 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/kaggle/meta-kaggle) | таблицы/дамп |
| **Kaggle: Discogs release data** | релизы Discogs | 0.27 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/sohrabdaemi/discogs-database-all-release-data) | небольшая, но реальная |

---

## 5. Логи

### 5.1 Loghub — реальные логи систем

Полный список и описания: [github.com/logpai/loghub](https://github.com/logpai/loghub). Все файлы — на [Zenodo record 8196385](https://zenodo.org/records/8196385).

| Лог | Строк | Размер | Прямая ссылка |
|-----|-------|--------|---------------|
| HDFS_v1 | 11.2M | 1.47 GiB | [HDFS_v1.zip](https://zenodo.org/records/8196385/files/HDFS_v1.zip?download=1) |
| HDFS_v2 | 71.1M | 16.06 GiB | [HDFS_v2.zip](https://zenodo.org/records/8196385/files/HDFS_v2.zip?download=1) |
| HDFS_v3 (TraceBench) | 14.8M | 2.96 GiB | [HDFS_v3_TraceBench.zip](https://zenodo.org/records/8196385/files/HDFS_v3_TraceBench.zip?download=1) |
| Hadoop | 394k | 48.6 MiB | [Hadoop.zip](https://zenodo.org/records/8196385/files/Hadoop.zip?download=1) |
| Spark | 33.2M | 2.75 GiB | [Spark.tar.gz](https://zenodo.org/records/8196385/files/Spark.tar.gz?download=1) |
| Zookeeper | 74k | 10.0 MiB | [Zookeeper.tar.gz](https://zenodo.org/records/8196385/files/Zookeeper.tar.gz?download=1) |
| OpenStack | 208k | 58.6 MiB | [OpenStack.tar.gz](https://zenodo.org/records/8196385/files/OpenStack.tar.gz?download=1) |
| BGL | 4.75M | 708.8 MiB | [BGL.zip](https://zenodo.org/records/8196385/files/BGL.zip?download=1) |
| HPC | 433k | 32.0 MiB | [HPC.zip](https://zenodo.org/records/8196385/files/HPC.zip?download=1) |
| Thunderbird | 211.2M | 29.60 GiB | [Thunderbird.tar.gz](https://zenodo.org/records/8196385/files/Thunderbird.tar.gz?download=1) |
| Windows | 114.6M | 26.09 GiB | [Windows.tar.gz](https://zenodo.org/records/8196385/files/Windows.tar.gz?download=1) |
| Linux | 25.6k | 2.25 MiB | [Linux.tar.gz](https://zenodo.org/records/8196385/files/Linux.tar.gz?download=1) |
| Android_v2 | 30.3M | 3.38 GiB | [Android_v2.zip](https://zenodo.org/records/8196385/files/Android_v2.zip?download=1) |
| HealthApp | 253k | 22.4 MiB | [HealthApp.tar.gz](https://zenodo.org/records/8196385/files/HealthApp.tar.gz?download=1) |
| Apache | 56k | 4.90 MiB | [Apache.tar.gz](https://zenodo.org/records/8196385/files/Apache.tar.gz?download=1) |
| OpenSSH | 655k | 70.0 MiB | [SSH.tar.gz](https://zenodo.org/records/8196385/files/SSH.tar.gz?download=1) |
| Proxifier | 21k | 2.42 MiB | [Proxifier.tar.gz](https://zenodo.org/records/8196385/files/Proxifier.tar.gz?download=1) |

### 5.2 HTTP/click/web-логи

| Датасет | Что внутри | Объём | Формат | Ссылки |
|---------|------------|-------|--------|--------|
| **NASA-HTTP** | 2 месяца HTTP-запросов к серверу KSC NASA | 42 MB gz / 373 MB raw | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/NASA-HTTP.html) |
| **Saskatchewan-HTTP** | 7 месяцев HTTP-логов университета | см. страницу | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/Sask-HTTP.html) |
| **ClarkNet-HTTP** | 2 недели HTTP-логов ISP | см. страницу | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/ClarkNet-HTTP.html) |
| **Calgary-HTTP** | год HTTP-логов | см. страницу | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/Calgary-HTTP.html) |
| **EPA-HTTP** | день HTTP-логов | см. страницу | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/EPA-HTTP.html) |
| **SDSC-HTTP** | день HTTP-логов | см. страницу | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/SDSC-HTTP.html) |
| **WorldCup98** | 1.3B HTTP-запросов | ~GB | ASCII | [описание](https://ita.ee.lbl.gov/html/contrib/WorldCup.html) |
| **Wikimedia pageviews** | почасовые просмотры страниц | сотни GB/год | `.gz` | [dumps](https://dumps.wikimedia.org/other/pageviews/) |
| **GitHub Archive** | все публичные события GitHub | сотни GB | JSON `.gz` | [gharchive.org](https://www.gharchive.org/) |
| **Criteo 1TB Click Logs** | 24 дня display-ads, 13 int + 26 categorical | ~1 TB | TSV | [HF dataset](https://huggingface.co/datasets/criteo/CriteoClickLogs) |
| **Avazu CTR** | click-through logs | ~5.9 GB train | CSV | [Kaggle](https://www.kaggle.com/c/avazu-ctr-prediction) |
| **Wikipedia Clickstream** | переходы между страницами | месячные файлы | TSV | [Meta](https://meta.wikimedia.org/wiki/Research:Wikipedia_clickstream) |
| **HTTP Archive** | HAR-архивы реальных сайтов | TB+ | HAR | [httparchive.org](https://httparchive.org/) |
| **Common Crawl** | WARC с ответами HTTP | сотни TB | WARC | [data.commoncrawl.org](https://data.commoncrawl.org/) · [сайт](https://commoncrawl.org/) |

---

## 6. Сетевые трейсы: IP/TCP, pcap

| Датасет | Что внутри | Объём | Формат | Ссылки | Доступ |
|---------|------------|-------|--------|--------|--------|
| **MAWI** | ежедневные 15-мин pcap с транзитного линка WIDE, с 2006 | 0.1–1 GB/день, архив TB+ | pcap | [архив](https://mawi.wide.ad.jp/mawi/) | открыто, research-only |
| **CAIDA Anonymized Internet Traces** | пассивные pcap, анонимизированные | ~100 GB на трейс | pcap | [CAIDA](https://www.caida.org/catalog/datasets/passive_dataset/) | AUP |
| **CIC-IDS2017** | 5 дней трафика, benign + атаки, pcap + CSV | ~десятки GB | pcap/CSV | [UNB CIC](https://www.unb.ca/cic/datasets/ids-2017.html) | открыто |
| **CIC-IDS2018** | 7 сценариев атак, pcap + system logs + CSV | ~десятки GB | pcap/CSV | [UNB CIC](https://www.unb.ca/cic/datasets/ids-2018.html) | открыто |
| **CIC-DDoS2019** | benign + DDoS, pcap + CSV | ~десятки GB | pcap/CSV | [UNB CIC](https://www.unb.ca/cic/datasets/ddos-2019.html) | открыто |
| **CICIoT2023** | IoT-трафик, 33 атаки | ~десятки GB | pcap/CSV | [UNB CIC](https://www.unb.ca/cic/datasets/iotdataset-2023.html) | открыто |
| **UNSW-NB15** | 100 GB raw traffic, 9 типов атак, pcap + Bro/Argus/CSV | 100 GB pcap | pcap/CSV | [UNSW](https://research.unsw.edu.au/projects/unsw-nb15-dataset) | открыто, academic |
| **TON_IoT** | IoT/IIoT telemetry + network traffic | десятки GB | pcap/CSV | [UNSW](https://research.unsw.edu.au/projects/toniot-datasets) | открыто, academic |
| **IoT-23** | 23 malware/benign IoT captures | ~44 GB | pcap + Zeek | [Stratosphere](https://www.stratosphereips.org/datasets-iot23) · [Kaggle](https://www.kaggle.com/datasets/surajsooraj26/iot-23) | открыто |
| **CTU-13** | 13 botnet captures + normal/background | ~десятки GB | pcap | [Stratosphere](https://www.stratosphereips.org/datasets-ctu13) | открыто |
| **Stratosphere malware captures** | malware traffic | разные | pcap | [datasets](https://www.stratosphereips.org/datasets-malware) | открыто |
| **DARPA 1998/1999** | intrusion detection evaluation, pcap | ~GB | pcap | [MIT LL](https://www.ll.mit.edu/r-d/datasets/1998-darpa-intrusion-detection-evaluation-dataset) | открыто |
| **Kitsune** | network attack dataset | 59.77 GB | pcap | [GitHub](https://github.com/ymirsky/Kitsune-py) · [Kaggle](https://www.kaggle.com/datasets/ymirsky/network-attack-dataset-kitsune) | открыто |
| **malware-traffic-analysis.net** | публичные pcap malware-кампаний | разные | pcap | [сайт](https://malware-traffic-analysis.net/) | открыто |
| **Netresec pcap collection** | публичные pcap | разные | pcap | [Netresec](https://www.netresec.com/?page=PcapFiles) | открыто |
| **Wireshark sample captures** | маленькие pcap для проверки парсеров | MB | pcap | [Wiki](https://wiki.wireshark.org/SampleCaptures) | открыто |
| **DNS-OARC DITL** | 50-часовые DNS pcap, ежегодно | TB+ | pcap | [DITL](https://www.dns-oarc.net/oarc/data/ditl) | по заявке, data sharing agreement |
| **CRAWDAD** | wireless/mobility packet traces | разные | pcap | [CRAWDAD](https://crawdad.org/) | часть открыта, часть по заявке |
| **RouteViews** | BGP updates/RIB | TB+ | MRT | [routeviews.org](https://routeviews.org/) | открыто |
| **RIPE RIS** | BGP updates/RIB | TB+ | MRT | [ris.ripe.net](https://ris.ripe.net/) | открыто |
| **RIPE Atlas** | измерения сети | TB+ | JSON | [atlas.ripe.net](https://atlas.ripe.net/) | аккаунт |
| **CAIDA Ark** | traceroute-измерения | TB+ | разные | [Ark](https://www.caida.org/projects/ark/) | открыто/AUP |

Дополнительно из Internet Traffic Archive (реальные пакеты/потоки):

| Трейс | Что внутри | Ссылка |
|-------|------------|--------|
| **LBL-PKT** | 2 часа wide-area packets | [описание](https://ita.ee.lbl.gov/html/contrib/LBL-PKT.html) |
| **LBL-TCP-3** | 2 часа wide-area TCP packets | [описание](https://ita.ee.lbl.gov/html/contrib/LBL-TCP-3.html) |
| **DEC-PKT** | 4 часа wide-area packets | [описание](https://ita.ee.lbl.gov/html/contrib/DEC-PKT.html) |
| **BC** | 4M packet traces LAN/WAN | [описание](https://ita.ee.lbl.gov/html/contrib/BC.html) |
| **LBL-CONN-7** | 30 дней TCP connections | [описание](https://ita.ee.lbl.gov/html/contrib/LBL-CONN-7.html) |
| **NPD-Routes** | route measurements | [описание](https://ita.ee.lbl.gov/html/contrib/NPD-Routes.html) |

---

## 7. Kaggle: конкретные датасеты

| Датасет | Что внутри | Объём | Формат | Ссылка |
|---------|------------|-------|--------|--------|
| **Hutter Prize** | enwik9 (1 GB текста) + зеркало | 0.93 GB | zip | [Kaggle](https://www.kaggle.com/datasets/jamesmcguigan/hutter-prize) |
| **Wikipedia Structured Contents** | структурированные статьи Wikipedia | 44.44 GB | JSON/Parquet | [Kaggle](https://www.kaggle.com/datasets/wikimedia-foundation/wikipedia-structured-contents) |
| **English Wikipedia SQLite** | статьи в SQLite | 19.97 GB | SQLite | [Kaggle](https://www.kaggle.com/datasets/jkkphys/english-wikipedia-articles-20170820-sqlite) |
| **Wikipedia dumps in SQLite** | markdown-like Wikipedia | 60.68 GB | SQLite | [Kaggle](https://www.kaggle.com/datasets/segfall/markdownlike-wikipedia-dumps-in-sqlite) |
| **Meta Kaggle** | метаданные Kaggle | 61.8 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/kaggle/meta-kaggle) |
| **arXiv Dataset** | 2M+ статей | 5.28 GB | JSON/CSV | [Kaggle](https://www.kaggle.com/datasets/Cornell-University/arxiv) |
| **IMDb Dataset** | фильмы/сериалы/рейтинги | 9.11 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/ashirwadsangwan/imdb-dataset) |
| **Yelp Dataset** | бизнесы, отзывы, фото | 8.65 GB | JSON | [Kaggle](https://www.kaggle.com/datasets/yelp-dataset/yelp-dataset) |
| **Olist Brazilian E-Commerce** | заказы, товары, платежи | 0.12 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/olistbr/brazilian-ecommerce) |
| **Amazon Product Reviews** | отзывы | 0.28 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/arhamrumi/amazon-product-reviews) |
| **Hacker News Posts** | посты/комментарии | 0.04 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/hacker-news/hacker-news-posts) |
| **Kitsune Network Attack** | pcap атак | 59.77 GB | pcap | [Kaggle](https://www.kaggle.com/datasets/ymirsky/network-attack-dataset-kitsune) |
| **IoT-23 Full** | pcap + Zeek | 44.13 GB | pcap | [Kaggle](https://www.kaggle.com/datasets/surajsooraj26/iot-23) |
| **CICIDS-2017** | pcap/CSV | 1.66 GB | pcap/CSV | [Kaggle](https://www.kaggle.com/datasets/bertvankeulen/cicids-2017) |
| **N-BaIoT** | IoT botnet traffic | 7.58 GB | CSV | [Kaggle](https://www.kaggle.com/datasets/mkashifn/nbaiot-dataset) |
| **UNSW-NB15 + CIC-IDS2017 PCAP** | labeled pcap | 0.32 GB | pcap | [Kaggle](https://www.kaggle.com/datasets/yasiralifarrukh/unsw-and-cicids2017-labelled-pcap-data) |
| **SQLite Sakila** | готовая SQLite БД | ~MB | SQLite | [Kaggle](https://www.kaggle.com/datasets/atanaskanev/sqlite-sakila-sample-database) |
| **Olist SQLite** | Olist в SQLite | 0.05 GB | SQLite | [Kaggle](https://www.kaggle.com/datasets/terencicp/e-commerce-dataset-by-olist-as-an-sqlite-database) |

> Kaggle открывается в браузере; автоматические HEAD/API-запросы иногда получают 404/403 — это не значит, что датасет удалён.

Поиск по Kaggle:

- [pcap](https://www.kaggle.com/datasets?search=pcap)
- [sqlite](https://www.kaggle.com/datasets?search=sqlite)
- [wikipedia dump](https://www.kaggle.com/datasets?search=wikipedia+dump)
- [network traffic](https://www.kaggle.com/datasets?search=network+traffic)
- [compression](https://www.kaggle.com/datasets?search=compression)
- [database dump](https://www.kaggle.com/datasets?search=database+dump)

---

## 8. Научные, числовые, векторные и графовые данные

| Датасет | Что внутри | Объём | Формат | Ссылки | Примечание |
|---------|------------|-------|--------|--------|------------|
| **SDRBench** | 15 научных датасетов: CESM-ATM, EXAALT, Hurricane ISABEL, HACC, NYX, NWChem, SCALE-LETKF, QMCPACK, Miranda, S3D, XGC, NSTX GPI, Basilisk-Turbulence | 1 GB – 106 GB | `.f32`, `.f64`, `.d64`, HDF5/ADIOS | [datasets](https://sdrbench.github.io/datasets.html) · [HF mirror](https://huggingface.co/datasets/sdrbench) · [GitHub](https://github.com/szcompressor/SDRBench) | **лучший источник настоящих fp64-массивов**: NWChem 16 GB, S3D 44 GB, Miranda 1.87 GB, XGC 1.2 GB, NSTX 4.1 GB |
| **SuiteSparse Matrix Collection** | 3000+ разреженных матриц в double | MB–десятки GB | `.mat`, `.rb`, Matrix Market | [sparse.tamu.edu](https://sparse.tamu.edu/) | настоящие fp64-матрицы |
| **NIST Matrix Market** | коллекция матриц | MB–GB | Matrix Market | [math.nist.gov](https://math.nist.gov/MatrixMarket/) | меньшая, но простая |
| **Big-ANN Benchmarks** | 10M–1B векторов, float32/uint8 | 10–100+ GB | `.fbin`, `.u8bin` | [сайт](https://big-ann-benchmarks.com/) · [GitHub](https://github.com/harsha-simhadri/big-ann-benchmarks) · [NeurIPS'23](https://big-ann-benchmarks.com/neurips23.html) | вектора для сжатия float-блоков |
| **SIFT/GIST (TEXMEX)** | 1M векторов SIFT/GIST | ~0.5–4 GB | `.fvecs`, `.ivecs` | [corpus-texmex](http://corpus-texmex.irisa.fr/) | классика для float32 |
| **Deep1B** | 1B векторов | ~96 GB | binary | [FAISS wiki](https://github.com/facebookresearch/faiss/wiki/Indexing-1B-vectors) | большой float32-корпус |
| **WebGraph / LAW** | сжатые web-графы | GB | WebGraph binary | [WebGraph](https://webgraph.di.unimi.it/) · [LAW datasets](http://law.di.unimi.it/datasets.php) | графовое сжатие |
| **SNAP** | графы: social, web, road, citation | MB–десятки GB | text/binary | [SNAP](https://snap.stanford.edu/data/) | реальные графы |
| **UCR Time Series** | 128 датасетов time series | MB | `.tsv` | [UCR](https://www.timeseriesclassification.com/) | numeric, но небольшие |
| **Monash Forecasting Archive** | большой набор time series | GB+ | `.csv`, `.tsf` | [Monash](https://forecastingdata.org/) | лучше UCR по объёму |
| **GenBank** | нуклеотидные последовательности | сотни GB | flat files | [NCBI FTP](https://ftp.ncbi.nlm.nih.gov/genbank/) | реальный genomic text |
| **1000 Genomes** | VCF/BAM варианты | TB+ | VCF/BAM | [International Genome](https://www.internationalgenome.org/data) | большой genomic corpus |
| **Xiph media** | raw YUV video | GB | YUV | [media.xiph.org](https://media.xiph.org/video/derf/) | несжатые видео-блоки |
| **Kodak** | 24 изображения | ~MB | PNG | [Kodak](http://r0k.us/graphics/kodak/) | только sanity |
| **DIV2K** | 1000 high-res изображений | ~20 GB | PNG | [DIV2K](https://data.vision.ee.ethz.ch/cvl/DIV2K/) | lossless images |

> Некоторые сайты (Canterbury, UCR, Kodak, Open Payments, SNIA IOTTA) могут отдавать 403 или JS-challenge автоматическим клиентам; в браузере они открываются.

---

## 9. Бенчмарки и статьи, из которых взяты данные

| Источник | Что даёт | Ссылка |
|----------|----------|--------|
| **Silesia Open Source Compression Benchmark** | результаты + корпус Silesia | [mattmahoney.net/dc/silesia.html](https://mattmahoney.net/dc/silesia.html) |
| **Large Text Compression Benchmark** | enwik9 и др., методика | [mattmahoney.net/dc/textdata.html](https://mattmahoney.net/dc/textdata.html) |
| **10GB Compression Benchmark** | 10 GB текстов | [mattmahoney.net/dc/10gb.html](https://mattmahoney.net/dc/10gb.html) |
| **Hutter Prize** | enwik9, правила и рекорды | [prize.hutter1.net](http://prize.hutter1.net/) |
| **Pizza&Chili** | 6 текстовых коллекций, ~4.36 GB | [pizzachili.dcc.uchile.cl](http://pizzachili.dcc.uchile.cl/) |
| **SDRBench** | научные f32/f64-данные и метрики | [sdrbench.github.io](https://sdrbench.github.io/) |
| **Big-ANN Benchmarks** | векторные датасеты и leaderboard | [big-ann-benchmarks.com](https://big-ann-benchmarks.com/) |
| **WebGraph** | framework и датасеты для graph compression | [webgraph.di.unimi.it](https://webgraph.di.unimi.it/) |
| **SuiteSparse** | коллекция double-матриц | [sparse.tamu.edu](https://sparse.tamu.edu/) |
| **UCR / Monash** | time series benchmarks | [UCR](https://www.timeseriesclassification.com/) · [Monash](https://forecastingdata.org/) |
| **lzbench** | быстрое сравнение компрессоров | [GitHub](https://github.com/inikep/lzbench) |
| **Twitter cache trace (OSDI'20)** | 54 кластера, cache workload | [paper](https://www.usenix.org/conference/osdi20/presentation/yang) · [data](https://github.com/twitter/cache-trace) |
| **Splitwise (ISCA'24)** | Azure LLM inference trace 2023 | [paper](https://www.microsoft.com/en-us/research/publication/splitwise-efficient-generative-llm-inference-using-phase-splitting/) · [data](https://github.com/Azure/AzurePublicDataset/blob/master/AzureLLMInferenceDataset2023.md) |
| **DynamoLLM (HPCA'25)** | Azure LLM inference trace 2024 | [arXiv](https://arxiv.org/abs/2408.00741) · [data](https://github.com/Azure/AzurePublicDataset/blob/master/AzureLLMInferenceDataset2024.md) |
| **Serverless in the Wild (ATC'20)** | Azure Functions 2019 | [paper](https://www.microsoft.com/en-us/research/uploads/prod/2020/05/serverless-ATC20.pdf) · [data](https://github.com/Azure/AzurePublicDataset/blob/master/AzureFunctionsDataset2019.md) |
| **Resource Central (SOSP'17)** | Azure VM trace 2017 | [paper](https://www.microsoft.com/en-us/research/wp-content/uploads/2017/10/Resource-Central-SOSP17.pdf) · [data](https://github.com/Azure/AzurePublicDataset/blob/master/AzurePublicDatasetV1.md) |
| **Beware of Fragmentation (ATC'23)** | Alibaba GPU trace 2023 | [paper](https://www.usenix.org/conference/atc23/presentation/weng) · [data](https://github.com/alibaba/clusterdata/tree/master/cluster-trace-gpu-v2023) |

---

## 10. Что выбрать под конкретную задачу

| Задача | Рекомендация | Почему |
|--------|--------------|--------|
| Текст / XML / JSON | Silesia (dickens, webster, xml), enwik9, Wikimedia XML, Stack Exchange, Loghub | разные алфавиты и структура, большие объёмы |
| SQL / RDBMS-страницы | MusicBrainz, Wikimedia `pagelinks`/`page`, MySQL employees, SQLite Wikipedia | реальные INSERT/COPY-строки, много повторов и локальности |
| fp32-веса | Gemma-2-9B/27B, GPT-2 XL, T5-3B, DeepSeek-V2-Lite-fp32, Mistral-7B-fp32 | настоящие float32-тензоры, разные архитектуры |
| fp64-веса/числа | RealVisXL_V5.0_FP64, SDRBench `.d64`, SuiteSparse | реальный double, а не «сгенерированный шум» |
| Логи | Loghub HDFS_v2/Thunderbird/Windows, NASA/Sask HTTP | строковые payload'ы с сильной локальностью |
| Сеть / IP / TCP | MAWI, CAIDA, CIC-IDS, UNSW-NB15, IoT-23 | настоящие пакеты, разные протоколы |
| Трейсы ЦОД (таблицы) | Azure V2, Google 2011, Alibaba 2018, Twitter cache | реальные event-таблицы с временами/ID/ресурсами |
| Векторы / float-блоки | Big-ANN, SIFT/GIST, Deep1B | float32/uint8, большие блоки |
| Графы | WebGraph/LAW, SNAP | реальные графы и разное распределение степеней |

---

## 11. Ограничения и важные оговорки

1. **Трейсы ЦОД — это в основном metadata.** Azure/Google/Alibaba/Philly/Twitter не публикуют содержимое запросов; в них есть времена, ID, размеры, ресурсы. Для сжатия самих данных используйте SQL-дампы, логи, pcap и веса.
2. **FP64-LLM почти нет.** Официальные Qwen/DeepSeek/Llama — BF16/FP16. Gemma-2 — счастливое исключение с F32. Единственный найденный F64-чекпоинт — community RealVisXL. Для честного fp64-теста берите SDRBench/SuiteSparse.
3. **Gated/credential:** Gemma и Llama на HF требуют принятия лицензии; PhysioNet — credential + training; CAIDA и DNS-OARC — AUP/заявка; SNIA IOTTA может показывать JS-challenge; Kaggle — аккаунт.
4. **Уже сжатые форматы** (JPEG, MP4, Parquet, `.gz`, `.zst`) плохо подходят для проверки сырого блочного сжатия: они уже энтропийно сжаты. Для block-тестов лучше raw/numeric/log/SQL/pcap/weights. Parquet полезен как «табличный, но уже сжатый» контроль.
5. **Размеры меняются.** Wikimedia, MusicBrainz, OpenAlex, arXiv и Kaggle-датасеты обновляются; проверяйте актуальный размер на странице.
6. **Лицензии:** большинство научных наборов — CC-BY/CC0, но у моделей свои license (Gemma, Llama), у PhysioNet — data use agreement, у Kaggle — свои условия. Перед публикацией результатов цитируйте статьи из раздела 9.
7. **Сгенерированные нагрузки не включены:** TPC-H/TPC-DS, YCSB, Sysbench, fio и синтетические трассы специально не добавлял.

---

## 12. Мини-план тестирования (если нужно быстро)

1. **Sanity:** Silesia (12 файлов) + enwik8 — проверить, что блоковый формат/индексы работают.
2. **Текст:** enwik9 + `dickens`/`webster` из Silesia + Wikimedia `pagelinks.sql` — сравнить block-компрессоры на тексте и SQL.
3. **Бинарные веса:** GPT-2 XL (6.1 GB) → Gemma-2-9B F32 (35 GB) → DeepSeek-V2-Lite-fp32 (59 GB). Резать на блоки 4/16/64/256 KB.
4. **FP64:** SDRBench NWChem (16 GB double) + Miranda (1.87 GB double) + RealVisXL FP64 (26 GB) — проверить, что алгоритм не ломается на double и на «почти случайных» мантиссах.
5. **БД:** MusicBrainz main dump (7 GB) + Wikimedia `page.sql` (2.4 GB) + MySQL employees (167 MB).
6. **Логи:** Loghub HDFS_v2 (16 GB) + Thunderbird (29.6 GB) — строковые данные с высокой локальностью.
7. **Сеть:** MAWI за несколько дней + CIC-IDS2017 pcap — реальные пакеты.
8. **ЦОД:** Azure V2 (156 GB) или Google 2011 (41 GB) — табличные числовые блоки.

Такой набор покрывает текст, SQL, бинарные float32, double, логи, pcap и табличные трейсы, не требуя генерировать нагрузку.